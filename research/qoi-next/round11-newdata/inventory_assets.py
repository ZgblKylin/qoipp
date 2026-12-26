#!/usr/bin/env python3
# Round11 newdata: inventory only (alpha/K/source-hash); no codec is run here.
import os, sys, json, csv, time, hashlib, argparse
from collections import defaultdict, Counter
from PIL import Image
import numpy as np
if hasattr(sys.stdout,'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
HERE=os.path.dirname(os.path.abspath(__file__))
ROOT=os.path.abspath(os.path.join(HERE,'..','..','..'))
BUILD=os.path.join(ROOT,'bin','qoi-next-research','build-round11-newdata')
RES=os.path.join(ROOT,'research','qoi-next','round11-newdata','results')
# Local excluded owner roots are machine-specific and live only in ignored build-round11-newdata/excluded_roots.json.
ROUND10_EXCLUDED_ROOTS=json.load(open(os.path.join(BUILD,'excluded_roots.json'),encoding='utf-8'))
MAX_BYTES=12_000_000; MIN_PX=4096; MAX_PX=4_000_000
def norm(p): return os.path.normcase(os.path.abspath(p))
def sha_file(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for c in iter(lambda:f.read(1<<20),b''): h.update(c)
    return h.hexdigest()
def read_csv(p,delim=','):
    with open(p,newline='',encoding='utf-8-sig') as f: return list(csv.DictReader(f,delimiter=delim))
def read_json(p): return json.load(open(p,encoding='utf-8'))
def load_exclusions():
    paths=set(); shas=set(); dirs=set(); raw_shas=set(); per={}
    for k,rel in [('round6','bin/qoi-next-research/data/round6/manifest.json'),('round7','bin/qoi-next-research/data/round7/manifest.json'),('round8','bin/qoi-next-research/data/round8/manifest.json'),('round9_alpha','bin/qoi-next-research/data/round9/alpha_manifest.json'),('round9_video','bin/qoi-next-research/data/round9/video_manifest.json')]:
        m=read_json(os.path.join(ROOT,rel)); recs=[]
        for it in m.get('items',[]):
            s=it.get('source') or {}
            if s.get('path'): recs.append((s.get('path'),s.get('sha256')))
            for v in (it.get('layouts') or {}).values():
                if isinstance(v,dict) and v.get('sha256'): raw_shas.add(v['sha256'].lower())
        sv=m.get('source_videos')
        if isinstance(sv,list):
            for s in sv:
                if s.get('path'): recs.append((s.get('path'),s.get('sha256')))
        per[k]=len(recs)
        for p,h in recs:
            paths.add(norm(p)); dirs.add(os.path.dirname(norm(p)))
            if h: shas.add(h.lower())
    for r in read_csv(os.path.join(ROOT,'research/qoi-next/corpus/results/inventory.csv')):
        p=r['source']
        if not os.path.isabs(p): p=os.path.join(ROOT,p)
        paths.add(norm(p)); dirs.add(os.path.dirname(norm(p))); shas.add(r['source_sha256'].lower())
    # round10-newdata: tracked anonymous CSV gives source sha + every layout raw sha; local paths not kept -> exclude its entire source roots.
    r10=read_csv(os.path.join(ROOT,'research/qoi-next/round10-newdata/results/newdata_items.csv'))
    for r in r10:
        shas.add(r['source_sha256'].lower())
        for k in r:
            if k.endswith('_sha256') and k not in ('source_sha256',): raw_shas.add(r[k].lower())
    # old 45 raw files
    a9=read_csv(os.path.join(ROOT,'research/qoi-next/alpha9/items_alpha9.tsv'),'\t')
    for r in a9:
        for k in ('rgba32','yuva420p','i420','rgb24'):
            p=r.get(k,'')
            if p and os.path.exists(os.path.join(ROOT,p)): raw_shas.add(sha_file(os.path.join(ROOT,p)).lower())
    per['round10_items']=len(r10); per['old45_items']=len(a9)
    return {'paths':paths,'shas':shas,'dirs':dirs,'raw_shas':raw_shas,'per':per}
def check_covered(p,ex):
    n=norm(p); d=os.path.dirname(n)
    # explicit whole-tree exclusions for round10 owner roots (local list only in ignored exclusion config)
    low=n.lower()
    for rr in ROUND10_EXCLUDED_ROOTS:
        rl=norm(rr).lower()
        if low==rl or low.startswith(rl+os.sep): return 'round10_owner_root'
    if n in ex['paths']: return 'source_path'
    if d in ex['dirs']: return 'source_parent_dir'
    return None
def kstats(im):
    rgba=np.asarray(im.convert('RGBA'),dtype=np.uint8)
    a=rgba[...,3]; amin=int(a.min()); amax=int(a.max()); au=int(np.unique(a).size)
    if not (amin<255 and au>1): return None
    h,w=a.shape
    p=rgba.reshape(-1,4).view(np.uint32).reshape(-1)
    k=int(np.unique(p).size)
    rgb=rgba[...,:3].reshape(-1,3).astype(np.uint32)
    packed=(rgb[:,0]<<16)|(rgb[:,1]<<8)|rgb[:,2]
    kr=int(np.unique(packed).size)
    zero=int((a==0).sum()); full=int((a==255).sum())
    return dict(w=int(w),h=int(h),K_rgba=k,K_rgb=kr,alpha_min=amin,alpha_max=amax,alpha_unique=au,
        zero_pct=round(zero/(w*h)*100,4),full_pct=round(full/(w*h)*100,4),partial_pct=round((w*h-zero-full)/(w*h)*100,4),source_mode=im.mode)
def bucket(k):
    if k<64: return 'lt64'
    if k<=512: return 'c256'
    if k<=16384: return 'thousands'
    return 'continuous'
# Local root specs (machine-specific) are kept only in ignored build-round11-newdata/inventory_specs.json.
# The tracked script contains no local user/product paths; main loads JSON rows (root,pool,source_type,fmode).
def family_of(pool,fmode,base,cur):
    rel=os.path.relpath(cur,base)
    if fmode=='rpg_category':
        parts=rel.split(os.sep)
        catalog=parts[0] if parts else '.'
        return ('rpg_rtp',parts[-1])   # canonical category across 2000/2003/installed copies
    if fmode=='vscode_rel':
        import re
        parts=rel.split(os.sep)
        if len(parts)>1 and re.fullmatch(r'[0-9a-f]{10}',parts[0]): rel=os.sep.join(parts[1:])
        return ('vscode_like_app',rel)   # shared canonical family for VS Code & its fork; SHA dedupe still applies
    if fmode=='ecloud_module':
        parts=rel.split(os.sep)
        return ('ecloud_module',parts[0] if parts else rel)   # module-level family across resolution variants
    return (pool,rel)
def main():
    ap=argparse.ArgumentParser(); ap.add_argument('--only',default=''); args=ap.parse_args()
    SPECS=json.load(open(os.path.join(BUILD,'inventory_specs.json'),encoding='utf-8'))
    t0=time.time(); ex=load_exclusions(); print('[exclusions]', {k:len(v) for k,v in ex.items() if isinstance(v,set)}, ex['per'])
    rows=[]; skip_counts=defaultdict(Counter)
    for base,pool,stype,fmode in SPECS:
        if args.only and pool!=args.only: continue
        if not os.path.isdir(base): print('MISSING',base); continue
        tp=time.time(); n=0
        for cur,ds,fs in os.walk(base):
            ds[:]=[d for d in ds if d not in ('.git','node_modules','__pycache__','.venv','venv','.cache','.next')]
            for f in fs:
                if not f.lower().endswith('.png'): continue
                p=os.path.join(cur,f); skip_counts[pool]['png_total']+=1
                cov=check_covered(p,ex)
                if cov: skip_counts[pool][cov]+=1; continue
                try:
                    sz=os.path.getsize(p)
                    if sz>MAX_BYTES: skip_counts[pool]['too_large_bytes']+=1; continue
                    with Image.open(p) as im:
                        if im.format!='PNG': skip_counts[pool]['not_png']+=1; continue
                        w,h=im.size
                        if w*h<MIN_PX: skip_counts[pool]['too_few_pixels']+=1; continue
                        if w*h>MAX_PX: skip_counts[pool]['too_many_pixels']+=1; continue
                        z=kstats(im)
                    if z is None: skip_counts[pool]['alpha_constant_or_opaque']+=1; continue
                    sh=sha_file(p)
                    if sh in ex['shas']: skip_counts[pool]['source_sha_historical']+=1; continue
                except Exception as e:
                    skip_counts[pool]['error_'+type(e).__name__]+=1; continue
                fam=family_of(pool,fmode,base,cur); n+=1
                rows.append(dict(pool=pool,source_type=stype,family='|'.join(fam),path=p,rel=os.path.relpath(p,base).replace('\\','/'),bytes=sz,sha256=sh,
                    bucket=bucket(z['K_rgba']),**z))
        print('[pool] %s pngs=%d analyzed=%d skipped=%s secs=%.1f' % (pool,skip_counts[pool]['png_total'],n,dict(skip_counts[pool]),time.time()-tp))
    json.dump(rows,open(os.path.join(BUILD,'inventory_candidates.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    # summary: alpha-varying analyzed candidates by pool and bucket; dedupe by SHA for aggregate
    uniq={r['sha256']:r for r in rows}
    print('[unique shas]',len(uniq),'of rows',len(rows))
    agg=defaultdict(lambda:defaultdict(int))
    for r in rows: agg[r['pool']]['total']+=1; agg[r['pool']][r['bucket']]+=1
    print('[buckets by pool, before selection]')
    for pool in sorted(agg): print(' ',pool,dict(agg[pool]))
    # family-level counts (a family may contain candidates in several buckets)
    fam_b=defaultdict(Counter)
    for r in rows: fam_b[r['bucket']][r['family']]+=1
    print('[families per bucket]', {b:len(v) for b,v in fam_b.items()})
    # write ignored summary (no paths)
    summ=dict(schema='qoi-next-round11-inventory-v1',generated_by='inventory_assets.py',exclusion_counts={k:len(v) for k,v in ex.items() if isinstance(v,set)},exclusion_per=ex['per'],skipped=skip_counts,rows_analyzed=len(rows),unique_source_shas=len(uniq),by_pool={k:dict(v) for k,v in agg.items()},families_per_bucket={b:len(v) for b,v in fam_b.items()},unique_by_bucket=dict(Counter(bucket(r['K_rgba']) for r in uniq.values())))
    json.dump(summ,open(os.path.join(BUILD,'inventory_summary.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    print('done secs',round(time.time()-t0,1))
if __name__=='__main__': main()
