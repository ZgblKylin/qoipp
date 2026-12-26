#!/usr/bin/env python3
# Summarize actual upstream QOI RGBA32 / QOY4 YUVA420P full streams on round10 new items.
import csv, hashlib, json, os, sys, collections
if hasattr(sys.stdout,'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.abspath(os.path.join(HERE,'..','..','..'))
B=os.path.join(ROOT,'bin/qoi-next-research/build-round10-newdata'); RES=os.path.join(HERE,'results')
def sha_file(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for c in iter(lambda:f.read(1<<20),b''): h.update(c)
    return h.hexdigest()
items={r['id']:r for r in csv.DictReader(open(os.path.join(RES,'newdata_items.csv'),encoding='utf-8',newline=''))}
raw=list(csv.DictReader(open(os.path.join(B,'upstream_raw.csv'),encoding='utf-8',newline='')))
assert len(raw)==len(items)*2, (len(raw),len(items))
rows=[]; bad=[]
for r in raw:
    id=r['id']; it=items[id]; lay=r['layout']
    if lay=='rgba32': fn=os.path.join(B,'upstream_streams',id+'_rgba32.qoi'); rt=int(r['qoi_roundtrip']); lrt=''
    elif lay=='yuva420p': fn=os.path.join(B,'upstream_streams',id+'_yuva420p.qoy'); rt=int(r['qoy_roundtrip']); lrt=int(r['layout_roundtrip'])
    else: raise SystemExit('unexpected layout '+lay)
    sz=os.path.getsize(fn); sh=sha_file(fn)
    if sz!=int(r['bytes']) or rt!=1 or (lay=='yuva420p' and lrt!=1): bad.append(id)
    row=dict(id=id,set=it['set'],group=it['group'],layout=lay,width=int(it['width']),height=int(it['height']),pixels=int(it['pixels']),
             upstream=('qoi' if lay=='rgba32' else 'qoy4'),bytes=sz,bpp=round(8.0*sz/int(it['pixels']),6),stream_sha256=sh,roundtrip_exact=rt,layout_roundtrip=lrt)
    rows.append(row)
# order by item then layout rgba32 first
def kind(r): return 0 if r['layout']=='rgba32' else 1
rows.sort(key=lambda r:(r['id'],kind(r)))
assert not bad, bad
with open(os.path.join(RES,'upstream_baseline.csv'),'w',encoding='utf-8',newline='') as f:
    cols=['id','set','group','layout','width','height','pixels','upstream','bytes','bpp','stream_sha256','roundtrip_exact','layout_roundtrip']
    w=csv.DictWriter(f,fieldnames=cols); w.writeheader(); w.writerows(rows)
def agg(keyf):
    d=collections.defaultdict(lambda: {'items':0,'pixels':0,'bytes':0})
    for r in rows:
        k=keyf(r); d[k]['items']+=1; d[k]['pixels']+=int(r['pixels']); d[k]['bytes']+=int(r['bytes'])
    for k,v in d.items(): v['bpp']=round(8.0*v['bytes']/v['pixels'],6)
    return dict(d)
summ=dict(n_items=len(items),n_streams=len(rows),pixels=sum(int(v['pixels']) for v in items.values()),
          by_layout=agg(lambda r:r['layout']),by_set_layout=agg(lambda r:r['set']+'/'+r['layout']),by_group_layout=agg(lambda r:r['group']+'/'+r['layout']),
          roundtrip_exact=sum(r['roundtrip_exact'] for r in rows),layout_roundtrip_exact=sum(1 for r in rows if r['layout']=='yuva420p' and r['layout_roundtrip']==1),bad=bad)
json.dump(summ,open(os.path.join(RES,'upstream_baseline_summary.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
print(json.dumps({k:summ[k] for k in ('n_items','n_streams','pixels','by_set_layout','roundtrip_exact','layout_roundtrip_exact','bad')},ensure_ascii=False,indent=1))
