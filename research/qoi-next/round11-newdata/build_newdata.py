#!/usr/bin/env python3
# Round11 newdata: materialize frozen transparent PNGs as RGBA32/YUVA420P raw and anonymous metadata.
# Raw/layout bytes only under ignored bin/qoi-next-research/build-round11-newdata; tracked results stay anonymous.
import os, sys, json, csv, hashlib, time, collections
from PIL import Image
import numpy as np
if hasattr(sys.stdout,'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
sys.dont_write_bytecode = True
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.abspath(os.path.join(HERE,'..','..','..'))
BUILD=os.path.join(ROOT,'bin','qoi-next-research','build-round11-newdata'); RES=os.path.join(HERE,'results')
sys.path.insert(0, HERE)
import inventory_assets as invmod
def sha_bytes(b): return hashlib.sha256(b).hexdigest()
def sha_file(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for c in iter(lambda:f.read(1<<20),b''): h.update(c)
    return h.hexdigest()
def i420_from_rgb(rgb):
    R=rgb[...,0].astype(np.int32); G=rgb[...,1].astype(np.int32); B=rgb[...,2].astype(np.int32)
    Y=((((66*R+129*G+25*B+128)>>8)+16).clip(0,255)).astype(np.uint8)
    U=((((-38*R-74*G+112*B+128)>>8)+128).clip(0,255)).astype(np.uint8)
    V=((((112*R-94*G-18*B+128)>>8)+128).clip(0,255)).astype(np.uint8)
    h,w=rgb.shape[:2]; cw,ch=(w+1)//2,(h+1)//2
    if w&1: U=np.pad(U,((0,0),(0,1)),mode='edge'); V=np.pad(V,((0,0),(0,1)),mode='edge')
    if h&1: U=np.pad(U,((0,1),(0,0)),mode='edge'); V=np.pad(V,((0,1),(0,0)),mode='edge')
    Uc=((U.reshape(ch,2,cw,2).astype(np.int32).sum(axis=(1,3))+2)>>2).astype(np.uint8)
    Vc=((V.reshape(ch,2,cw,2).astype(np.int32).sum(axis=(1,3))+2)>>2).astype(np.uint8)
    return Y.tobytes()+Uc.tobytes()+Vc.tobytes()
def main():
    t0=time.time(); sel=json.load(open(os.path.join(BUILD,'selection_frozen.json'),encoding='utf-8'))['items']
    ex=invmod.load_exclusions(); os.makedirs(os.path.join(BUILD,'raw'),exist_ok=True)
    print('[load] frozen items',len(sel),'historical exclusion counts',{k:len(v) for k,v in ex.items() if isinstance(v,set)})
    items=[]; manifest=[]; issues=[]
    for s in sel:
        src=s['path']; id=s['id']
        cov=invmod.check_covered(src,ex)
        if cov: raise SystemExit('covered source '+id+':'+cov)
        srcsha=sha_file(src)
        if srcsha!=s['source_sha256']: raise SystemExit('source sha changed '+id)
        if srcsha in ex['shas']: raise SystemExit('source sha historical '+id)
        with Image.open(src) as im:
            if im.format!='PNG': raise SystemExit('not PNG '+id)
            if im.size!=(s['width'],s['height']): raise SystemExit('size changed '+id)
            rgba=np.asarray(im.convert('RGBA'),dtype=np.uint8).copy()
        h,w=rgba.shape[:2]; px=w*h; a=rgba[...,3]
        k=int(np.unique(rgba.reshape(-1,4).view(np.uint32).reshape(-1)).size)
        if k!=s['K_rgba']: raise SystemExit('K changed '+id+' '+str(k)+' vs '+str(s['K_rgba']))
        if not (int(a.min())<255 and int(np.unique(a).size)>1): raise SystemExit('alpha not varying '+id)
        rgb=rgba[...,:3].copy(); alpha=rgba[...,3].copy()
        i420=i420_from_rgb(rgb); yuva=i420+alpha.tobytes()
        raw={'rgba32':rgba.tobytes(),'i420':i420,'alpha':alpha.tobytes(),'yuva420p':yuva}
        cw,ch=(w+1)//2,(h+1)//2; cn=cw*ch
        assert len(raw['rgba32'])==px*4 and len(raw['alpha'])==px and len(raw['i420'])==px+2*cn and len(raw['yuva420p'])==px+2*cn+px
        d=os.path.join(BUILD,'raw',id); os.makedirs(d,exist_ok=True); layouts={}
        for name,data in raw.items():
            p=os.path.join(d,name+'.raw'); open(p,'wb').write(data)
            layouts[name]=dict(path='raw/%s/%s.raw'%(id,name),bytes=len(data),sha256=sha_bytes(data))
        row=dict(id=id,bucket=s['bucket'],source_type=s['source_type'],width=w,height=h,pixels=px,K_rgba=k,K_rgb=s['K_rgb'],source_mode=s['source_mode'],
            alpha_min=s['alpha_min'],alpha_max=s['alpha_max'],alpha_unique=s['alpha_unique'],alpha_zero_pct=s['alpha_zero_pct'],alpha_full_pct=s['alpha_full_pct'],alpha_partial_pct=s['alpha_partial_pct'],
            png_bytes=s['png_bytes'],source_sha256=srcsha,
            rgba32_bytes=layouts['rgba32']['bytes'],rgba32_sha256=layouts['rgba32']['sha256'],
            i420_bytes=layouts['i420']['bytes'],i420_sha256=layouts['i420']['sha256'],
            alpha_bytes=layouts['alpha']['bytes'],alpha_sha256=layouts['alpha']['sha256'],
            yuva420p_bytes=layouts['yuva420p']['bytes'],yuva420p_sha256=layouts['yuva420p']['sha256'])
        items.append(row)
        manifest.append(dict(row,source=dict(path=src,bytes=os.path.getsize(src),sha256=srcsha,parent_dir=os.path.dirname(os.path.abspath(src))),layouts=layouts))
    # ---------- validation: reread every raw and recheck historical raw SHA disjointness ----------
    v=dict(schema='qoi-next-round11-newdata-validation-v1',total=len(items))
    src_shas=[r['source_sha256'] for r in items]
    v['source_sha_unique']=len(set(src_shas)); v['cross_item_source_sha_dups']=len(src_shas)-len(set(src_shas))
    v['source_path_in_historical']=sum(1 for m in manifest if invmod.norm(m['source']['path']) in ex['paths'])
    v['source_parent_dir_in_historical_or_round10root']=sum(1 for m in manifest if invmod.norm(m['source']['path']) in ex['dirs'])
    v['source_sha_in_historical_or_round10']=sum(1 for s in src_shas if s in ex['shas'])
    v['old119_source_sha_hits']=0  # old45 source sha are in historical manifests/corpus union; round10 source sha in ex['shas']
    v['round10_source_sha_hits']=len(set(src_shas)&set(r['source_sha256'] for r in invmod.read_csv(os.path.join(ROOT,'research/qoi-next/round10-newdata/results/newdata_items.csv'))))
    v['all_alpha_varying']=all(r['alpha_min']<255 and r['alpha_unique']>1 for r in items)
    # path/root exclusion: selected paths must not live under old round roots
    forbidden_roots=json.load(open(os.path.join(BUILD,'excluded_roots.json'),encoding='utf-8'))
    v['explicit_round10_root_hits']=sum(1 for m in manifest if any(invmod.norm(m['source']['path']).lower().startswith(invmod.norm(fr).lower()+os.sep) for fr in forbidden_roots))
    # parent dirs unique across selected sources
    pdirs=[os.path.dirname(invmod.norm(m['source']['path'])) for m in manifest]
    v['selected_parent_dirs_unique']=len(set(pdirs)); v['selected_dir_dups']=len(pdirs)-len(set(pdirs))
    # reread raw bytes
    bad=[]; cross=collections.Counter()
    for m in manifest:
        for name,l in m['layouts'].items():
            p=os.path.join(BUILD,l['path'])
            if os.path.getsize(p)!=l['bytes'] or sha_file(p)!=l['sha256']: bad.append(m['id']+':'+name)
            cross[(name,l['sha256'])]+=1
    v['raw_files_checked']=sum(len(m['layouts']) for m in manifest); v['raw_bad']=bad
    v['cross_item_raw_duplicates']={name:sum(1 for (n,s),c in cross.items() if n==name and c>1) for name in ['rgba32','i420','alpha','yuva420p']}
    for name in ['rgba32','i420','alpha','yuva420p']:
        v[name+'_raw_sha_in_historical']=sum(1 for m in manifest if m['layouts'][name]['sha256'] in ex['raw_shas'])
    v['raw_sha_in_historical_or_old119']=sum(v[name+'_raw_sha_in_historical'] for name in ['rgba32','i420','alpha','yuva420p'])
    v['source_sha_bucket_counts']=dict(collections.Counter(r['bucket'] for r in items))
    # source_sha must not repeat historical path overlap etc
    checks=[v['cross_item_source_sha_dups']==0,v['source_sha_unique']==len(items),v['source_path_in_historical']==0,v['source_parent_dir_in_historical_or_round10root']==0,
        v['source_sha_in_historical_or_round10']==0,v['round10_source_sha_hits']==0,v['all_alpha_varying'],v['explicit_round10_root_hits']==0,
        v['selected_dir_dups']==0,not bad,v['cross_item_raw_duplicates']['rgba32']==0,v['cross_item_raw_duplicates']['i420']==0,v['cross_item_raw_duplicates']['yuva420p']==0,
        v['rgba32_raw_sha_in_historical']==0,v['yuva420p_raw_sha_in_historical']==0,v['i420_raw_sha_in_historical']==0,v['alpha_raw_sha_in_historical']==0]
    v['passed']=all(checks); v['issues']=[] if v['passed'] else [str(x) for x,ok in enumerate(checks) if not ok]
    if not v['passed']: print(json.dumps(v,ensure_ascii=False,indent=1)); raise SystemExit('VALIDATION FAILED')
    # ---------- tracked anonymous items ----------
    cols=['id','bucket','source_type','width','height','pixels','K_rgba','K_rgb','source_mode','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','png_bytes','source_sha256','rgba32_bytes','rgba32_sha256','i420_bytes','i420_sha256','alpha_bytes','alpha_sha256','yuva420p_bytes','yuva420p_sha256']
    with open(os.path.join(RES,'r11_items.csv'),'w',encoding='utf-8',newline='') as f:
        wri=csv.DictWriter(f,fieldnames=cols); wri.writeheader(); [wri.writerow({k:r[k] for k in cols}) for r in items]
    # stats per bucket/source type
    def agg(rs):
        return dict(items=len(rs),pixels=sum(r['pixels'] for r in rs),K_min=min(r['K_rgba'] for r in rs),K_max=max(r['K_rgba'] for r in rs),K_rgb_min=min(r['K_rgb'] for r in rs),K_rgb_max=max(r['K_rgb'] for r in rs),
            width_min=min(r['width'] for r in rs),width_max=max(r['width'] for r in rs),height_min=min(r['height'] for r in rs),height_max=max(r['height'] for r in rs),
            alpha_unique_min=min(r['alpha_unique'] for r in rs),alpha_unique_max=max(r['alpha_unique'] for r in rs),
            alpha_partial_min=min(r['alpha_partial_pct'] for r in rs),alpha_partial_max=max(r['alpha_partial_pct'] for r in rs),
            alpha_zero_min=min(r['alpha_zero_pct'] for r in rs),alpha_zero_max=max(r['alpha_zero_pct'] for r in rs),
            rgba32_total=sum(r['rgba32_bytes'] for r in rs),yuva420p_total=sum(r['yuva420p_bytes'] for r in rs))
    stats=dict(schema='qoi-next-round11-newdata-stats-v1',total_items=len(items),total_pixels=sum(r['pixels'] for r in items),by_bucket={},by_source_type={},by_bucket_source_type={},
        note='Purposive stratified sample of local software-bundled / open-source graphics; not natural transparent photos, not independent portraits, not a blind holdout for population inference. Frozen before codec runs.')
    for b in ['lt64','c256','thousands','continuous']:
        rs=[r for r in items if r['bucket']==b]; stats['by_bucket'][b]=agg(rs) if rs else dict(items=0)
    for st in sorted(set(r['source_type'] for r in items)): stats['by_source_type'][st]=agg([r for r in items if r['source_type']==st])
    for b in ['lt64','c256','thousands','continuous']:
        for st in sorted(set(r['source_type'] for r in items)):
            rs=[r for r in items if r['bucket']==b and r['source_type']==st]
            if rs: stats['by_bucket_source_type'][b+'|'+st]=agg(rs)
    json.dump(stats,open(os.path.join(RES,'r11_stats.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    json.dump(v,open(os.path.join(RES,'r11_validation.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    # ignored local manifest + anon TSV for upstream tool (paths relative to ROOT)
    man=dict(schema='qoi-next-round11-newdata-local-v1',note='IGNORED local manifest with source paths; do not copy local paths/filenames to tracked outputs.',
        conversions={'rgba32':'straight RGBA R,G,B,A; Pillow decode convert(RGBA), no ICC/premultiply/flatten; W*H*4',
                     'i420':'BT.601 limited integer from straight RGB: Y=((66R+129G+25B+128)>>8)+16; U=((-38R-74G+112B+128)>>8)+128; V=((112R-94G-18B+128)>>8)+128; odd edges padded by edge then 2x2 box average (sum+2)>>2; Y|U|V',
                     'alpha':'full-resolution straight alpha A, W*H',
                     'yuva420p':'i420 + full-res alpha A; Y|U|V|A; raw W*H + 2*ceil(W/2)*ceil(H/2) + W*H'},items=manifest)
    json.dump(man,open(os.path.join(BUILD,'newdata_manifest.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    with open(os.path.join(BUILD,'newdata_items.tsv'),'w',encoding='utf-8',newline='') as f:
        f.write('id\tcategory\tgroup\twidth\theight\tpixels\trgba_path\ti420_path\trgba32_sha256\n')
        for m in manifest:
            f.write('%s\t%s\t%s\t%d\t%d\t%d\t%s\t%s\t%s\n' % (m['id'],m['bucket'],m['source_type'],m['width'],m['height'],m['pixels'],
                os.path.relpath(os.path.join(BUILD,m['layouts']['rgba32']['path']),ROOT).replace('\\','/'),os.path.relpath(os.path.join(BUILD,m['layouts']['i420']['path']),ROOT).replace('\\','/'),m['layouts']['rgba32']['sha256']))
    with open(os.path.join(BUILD,'newdata_anon.tsv'),'w',encoding='utf-8',newline='') as f:
        f.write('id\tbucket\tsource_type\twidth\theight\tpixels\tK_rgba\trgba32\ti420\talpha\tyuva420p\tsource_sha256\n')
        for m in manifest:
            f.write('\t'.join([m['id'],m['bucket'],m['source_type'],str(m['width']),str(m['height']),str(m['pixels']),str(m['K_rgba'])]+[
                os.path.relpath(os.path.join(BUILD,m['layouts'][k]['path']),ROOT).replace('\\','/') for k in ['rgba32','i420','alpha','yuva420p']]+[m['source_sha256']])+'\n')
    print(json.dumps(dict(total=len(items),pixels=stats['total_pixels'],by_bucket={b:d['items'] for b,d in stats['by_bucket'].items()},raw_files=v['raw_files_checked'],passed=v['passed'],secs=round(time.time()-t0,1)),ensure_ascii=False))
if __name__=='__main__': main()
