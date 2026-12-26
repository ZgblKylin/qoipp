#!/usr/bin/env python3
# Freeze round11 newdata selection from the ignored inventory; no codec is run here.
import os, json, csv, collections, hashlib, sys, time
if hasattr(sys.stdout,'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
sys.dont_write_bytecode = True
HERE=os.path.dirname(os.path.abspath(__file__)); ROOT=os.path.abspath(os.path.join(HERE,'..','..','..'))
BUILD=os.path.join(ROOT,'bin','qoi-next-research','build-round11-newdata'); RES=os.path.join(HERE,'results')
sys.path.insert(0,HERE)
import inventory_assets as invmod
CAP=8; ALLOC_ORDER=['continuous','thousands','c256','lt64']
def priority(r):
    pool=r['pool']; rel=r['rel'].replace('\\','/')
    if pool=='rpg_runtime_graphics': return (1,'installed_runtime_sprite_atlas')
    if pool=='inkscape_bundle': return (2,'open_source_app_graphics')
    if pool=='camplayer_assets': return (3,'open_source_traffic_sign_assets')
    if pool=='wireshark_bundle' or pool=='python_docs_theme_assets': return (6,'software_docs_graphics')
    if pool=='typora_bundle':
        return (6,'software_docs_graphics') if rel.startswith('resources/Docs/img/') else (4,'software_ui_graphics')
    if pool=='genshin_launcher_bg': return (7,'installed_launcher_artwork')
    return (4,'software_ui_graphics')
def main():
    rows=json.load(open(os.path.join(BUILD,'inventory_candidates.json'),encoding='utf-8'))
    # dedupe across copies by source SHA; canonical row = lowest priority then regularized path
    bysha={}
    for r in rows:
        pr,st=priority(r); r2=dict(r); r2['priority']=pr; r2['source_type_group']=st
        key=(pr,os.path.normcase(r['path']))
        if r['sha256'] not in bysha or key < bysha[r['sha256']][0]: bysha[r['sha256']]=(key,r2)
    uniq=[v[1] for v in bysha.values()]
    # canonical family labels; ecloud module-level, vscode_like shared are already in r['family']
    fam_candidates=collections.defaultdict(list)
    for r in uniq: fam_candidates[r['family']].append(r)
    print('[unique sources]',len(uniq),'families',len(fam_candidates))
    fam_b=collections.defaultdict(set)
    for r in uniq: fam_b[r['bucket']].add(r['family'])
    print('[families per bucket before allocation]',{b:len(v) for b,v in fam_b.items()})
    ex=invmod.load_exclusions()
    used=set(); selected=[]; used_pixels=set(); dup_skips=collections.Counter(); dup_skip_detail=[]
    hist_skips=collections.Counter(); hist_skip_detail=[]
    def pixel_hash(r):
        from PIL import Image
        import numpy as np
        from build_newdata import i420_from_rgb
        with Image.open(r['path']) as im:
            rgba=np.asarray(im.convert('RGBA'),dtype=np.uint8).copy()
        rgb=rgba[...,:3].copy(); a=rgba[...,3].copy(); i420=i420_from_rgb(rgb)
        hs={'rgba32':hashlib.sha256(rgba.tobytes()).hexdigest(),'i420':hashlib.sha256(i420).hexdigest(),'alpha':hashlib.sha256(a.tobytes()).hexdigest(),'yuva420p':hashlib.sha256(i420+a.tobytes()).hexdigest()}
        hit=[k for k,h in hs.items() if h in ex['raw_shas']]
        return hs['rgba32'],hit
    for b in ALLOC_ORDER:
        # eligible families not yet used; per family representative = min source SHA among this bucket
        reps=[]
        for fam,rs in fam_candidates.items():
            if fam in used: continue
            bs=[r for r in rs if r['bucket']==b]
            if not bs: continue
            best=min(bs,key=lambda r:r['sha256'])
            reps.append(best)
        reps.sort(key=lambda r:(r['priority'],r['sha256']))
        print('[bucket %s] eligible_families=%d' % (b,len(reps)))
        chosen=0
        for r in reps:
            if chosen>=CAP: break
            ph,hist_hit=pixel_hash(r)
            if hist_hit:
                # raw-level collision with historical / old45 / round10 raws: skip the whole family seat, next eligible family fills it
                hist_skips[b]+=1; hist_skip_detail.append((b,r['priority'],r['sha256'][:12],hist_hit))
                print('   skip historical-raw collision',r['sha256'][:12],hist_hit); continue
            if ph in used_pixels:
                # decoded RGBA identical to an already-selected item (e.g. same bundled icon under another app asset): not an independent raw
                dup_skips[b]+=1; dup_skip_detail.append((b,r['priority'],r['sha256'][:12])); continue
            used.add(r['family']); used_pixels.add(ph); selected.append(r); chosen+=1
            print('   p%d K=%6d %4dx%-4d %-32s %s' % (r['priority'],r['K_rgba'],r['w'],r['h'],r['source_type_group'],r['sha256'][:12]))
        print('   selected_this_bucket=%d pixel_dup_skipped=%d' % (chosen,dup_skips[b]))
    # order selected for stable IDs: bucket allocation order then priority, sha
    b_order={b:i for i,b in enumerate(ALLOC_ORDER)}
    selected.sort(key=lambda r:(b_order[r['bucket']],r['priority'],r['sha256']))
    out=[]
    for i,r in enumerate(selected):
        out.append(dict(id='r11a%02d'%i, bucket=r['bucket'], source_type=r['source_type_group'], priority=r['priority'],
            width=r['w'],height=r['h'],pixels=r['w']*r['h'],K_rgba=r['K_rgba'],K_rgb=r['K_rgb'],source_mode=r['source_mode'],
            alpha_min=r['alpha_min'],alpha_max=r['alpha_max'],alpha_unique=r['alpha_unique'],alpha_zero_pct=r['zero_pct'],
            alpha_full_pct=r['full_pct'],alpha_partial_pct=r['partial_pct'],png_bytes=r['bytes'],source_sha256=r['sha256'],
            source_sha256_12=r['sha256'][:12], pool=r['pool'], family=r['family'], path=r['path'], rel=r['rel']))
    # validations
    issues=[]
    shas=[r['source_sha256'] for r in out]; fams=[r['family'] for r in out]; dirs=[os.path.dirname(os.path.normcase(os.path.abspath(r['path']))) for r in out]
    if len(set(shas))!=len(out): issues.append('sha_duplicate')
    if len(set(fams))!=len(out): issues.append('family_duplicate')
    if len(set(dirs))!=len(out): issues.append('parent_dir_duplicate')
    if any(r['alpha_min']>=255 or r['alpha_unique']<=1 for r in out): issues.append('alpha_not_varying')
    if any(not (r['K_rgba']==max(r['K_rgba'],2)) for r in out): pass
    if len(collections.Counter(r['bucket'] for r in out))!=len(set(r['bucket'] for r in out)): pass
    for r in out:
        k=r['K_rgba']; exp='lt64' if k<64 else 'c256' if k<=512 else 'thousands' if k<=16384 else 'continuous'
        if r['bucket']!=exp: issues.append('bucket_mismatch:'+r['id'])
    if issues: raise SystemExit('SELECTION ISSUES '+repr(issues))
    summary=dict(schema='qoi-next-round11-selection-v1', allocation_order=ALLOC_ORDER, cap_per_bucket=CAP,
        inventory_unique_sources=len(uniq), inventory_families=len(fam_candidates), families_per_bucket_before={b:len(v) for b,v in fam_b.items()},
        selected_total=len(out), selected_per_bucket=dict(collections.Counter(r['bucket'] for r in out)),
        selected_per_source_type=dict(collections.Counter(r['source_type'] for r in out)),
        selected_by_bucket_source_type={b:dict(collections.Counter(r['source_type'] for r in out if r['bucket']==b)) for b in ALLOC_ORDER},
        selected_pixels=sum(r['pixels'] for r in out), pixel_duplicate_families_skipped=dict(dup_skips), pixel_duplicate_skip_count=len(dup_skip_detail), historical_raw_collision_families_skipped=dict(hist_skips), historical_raw_collision_skip_count=len(hist_skip_detail), issues=issues,
        note='Purposive stratified sample of local software-bundled/open-source graphics; not random, not natural-photo sample, not a new independent blind holdout for population inference. Frozen before running any codec.')
    json.dump(dict(schema=summary['schema'],items=out),open(os.path.join(BUILD,'selection_frozen.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    json.dump(summary,open(os.path.join(RES,'selection_summary.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    cols=['id','bucket','source_type','width','height','pixels','K_rgba','K_rgb','source_mode','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','png_bytes','source_sha256']
    with open(os.path.join(BUILD,'selection_anonymous.csv'),'w',encoding='utf-8',newline='') as f:
        w=csv.DictWriter(f,fieldnames=cols); w.writeheader()
        for r in out: w.writerow({k:r[k] for k in cols})
    print(json.dumps({k:v for k,v in summary.items() if k not in ('note',)},ensure_ascii=False))
if __name__=='__main__': main()
