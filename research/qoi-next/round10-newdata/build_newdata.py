#!/usr/bin/env python3
# Round10 newdata: freeze two NEW holdout groups, emit raw layouts + anonymous item/validation results.
# Primary: software-bundled character illustration/reaction/logo PNGs from a local app repo (root passed via --st-root).
# Supplementary: fresh Windows SystemApps packages (pre-registered deterministic rule, see REPORT).
# Writes only research/qoi-next/round10-newdata/results and ignored bin/qoi-next-research/build-round10-newdata.
import argparse, collections, csv, hashlib, json, os, sys, time
from PIL import Image
import numpy as np
if hasattr(sys.stdout, 'reconfigure'): sys.stdout.reconfigure(encoding='utf-8')
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
RES = os.path.join(HERE, 'results')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-round10-newdata')
os.makedirs(RES, exist_ok=True)
os.makedirs(os.path.join(BUILD, 'raw'), exist_ok=True)
GROUPS_PRIMARY = ['new_char_expressions', 'new_char_card', 'new_reaction_small', 'new_ui_logo']
SKIP_DIRS = {'node_modules', '.git', '__pycache__', '.venv', 'venv', '.tox', 'site-packages', 'obj', 'target', '.next', '.cache'}
def sha_bytes(b): return hashlib.sha256(b).hexdigest()
def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for c in iter(lambda: f.read(1 << 20), b''): h.update(c)
    return h.hexdigest()
def norm(p): return os.path.normcase(os.path.abspath(p))
def read_csv(p, delim=','):
    with open(p, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f, delimiter=delim))
def read_json(p): return json.load(open(p, encoding='utf-8'))
def i420_from_rgb(rgb):
    # identical dataset-preparation formula to round9-newdata/build_alpha_new.py
    R = rgb[..., 0].astype(np.int32); G = rgb[..., 1].astype(np.int32); B = rgb[..., 2].astype(np.int32)
    Y = ((((66 * R + 129 * G + 25 * B + 128) >> 8) + 16).clip(0, 255)).astype(np.uint8)
    U = ((((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128).clip(0, 255)).astype(np.uint8)
    V = ((((112 * R - 94 * G - 18 * B + 128) >> 8) + 128).clip(0, 255)).astype(np.uint8)
    h, w = rgb.shape[:2]; cw, ch = (w + 1) // 2, (h + 1) // 2
    if w & 1:
        U = np.pad(U, ((0, 0), (0, 1)), mode='edge'); V = np.pad(V, ((0, 0), (0, 1)), mode='edge')
    if h & 1:
        U = np.pad(U, ((0, 1), (0, 0)), mode='edge'); V = np.pad(V, ((0, 1), (0, 0)), mode='edge')
    Uc = (((U.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2)).astype(np.uint8)
    Vc = (((V.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2)).astype(np.uint8)
    i420 = Y.tobytes() + Uc.tobytes() + Vc.tobytes()
    uv = np.empty((cw * ch, 2), dtype=np.uint8); uv[:, 0] = Uc.ravel(); uv[:, 1] = Vc.ravel()
    nv12 = Y.tobytes() + uv.tobytes()
    return i420, nv12
def alpha_stat(im):
    rgba = np.asarray(im.convert('RGBA'), dtype=np.uint8)
    a = rgba[..., 3].astype(np.int32)
    lo = int(a.min()); hi = int(a.max()); u = int(np.unique(a).size)
    if lo >= 255 or u <= 1: return None
    dh = float(np.abs(a[:, 1:] - a[:, :-1]).mean()) if a.shape[1] > 1 else 0.0
    dv = float(np.abs(a[1:, :] - a[:-1, :]).mean()) if a.shape[0] > 1 else 0.0
    return rgba, {'w': int(im.width), 'h': int(im.height), 'source_mode': im.mode, 'format': im.format,
                  'alpha_min': lo, 'alpha_max': hi, 'alpha_unique': u,
                  'alpha_zero_pct': round(float((a == 0).mean()) * 100.0, 4),
                  'alpha_full_pct': round(float((a == 255).mean()) * 100.0, 4),
                  'alpha_partial_pct': round(float(((a > 0) & (a < 255)).mean()) * 100.0, 4),
                  'alpha_mean_abs_dh': round(dh, 4), 'alpha_mean_abs_dv': round(dv, 4)}
def load_exclusions():
    paths=set(); shas=set(); dirs=set(); raw_shas=set(); per={}
    for k, rel in [('round6','bin/qoi-next-research/data/round6/manifest.json'),
                   ('round7','bin/qoi-next-research/data/round7/manifest.json'),
                   ('round8','bin/qoi-next-research/data/round8/manifest.json'),
                   ('round9_alpha','bin/qoi-next-research/data/round9/alpha_manifest.json'),
                   ('round9_video','bin/qoi-next-research/data/round9/video_manifest.json')]:
        m = read_json(os.path.join(ROOT, rel)); recs=[]
        for it in m.get('items', []):
            s = it.get('source') or {}
            if s.get('path'): recs.append((s.get('path'), s.get('sha256')))
            for v in (it.get('layouts') or {}).values():
                if isinstance(v, dict) and v.get('sha256'): raw_shas.add(v['sha256'].lower())
        sv = m.get('source_videos')
        if isinstance(sv, list):
            for s in sv:
                if s.get('path'): recs.append((s.get('path'), s.get('sha256')))
        per[k] = len(recs)
        for p, h in recs:
            paths.add(norm(p)); dirs.add(os.path.dirname(norm(p)))
            if h: shas.add(h.lower())
    corpus = read_csv(os.path.join(ROOT, 'research/qoi-next/corpus/results/inventory.csv'))
    for r in corpus:
        p = r['source']
        if not os.path.isabs(p): p = os.path.join(ROOT, p)
        paths.add(norm(p)); dirs.add(os.path.dirname(norm(p))); shas.add(r['source_sha256'].lower())
    # verify every old-45 item maps to a historical source (no raw-based guessing)
    a9 = read_csv(os.path.join(ROOT, 'research/qoi-next/alpha9/items_alpha9.tsv'), '\t')
    sets = collections.Counter(r['set'] for r in a9)
    assert sets == {'round9_holdout': 27, 'legacy15': 15, 'round8_alpha': 3}, sets
    corpus_names = {r['name'] for r in corpus}
    r8ids = {x['id'] for x in read_json(os.path.join(ROOT,'bin/qoi-next-research/data/round8/manifest.json'))['items']}
    r9ids = {x['id'] for x in read_json(os.path.join(ROOT,'bin/qoi-next-research/data/round9/alpha_manifest.json'))['items']}
    for r in a9:
        if r['set'] == 'legacy15': assert r['id'] in corpus_names, r['id']
        elif r['set'] == 'round8_alpha': assert r['id'] in r8ids, r['id']
        else: assert r['id'] in r9ids, r['id']
    return {'paths': paths, 'shas': shas, 'dirs': dirs, 'raw_shas': raw_shas, 'per_manifest_sources': per,
            'old45': dict(collections.Counter(r['set'] for r in a9))}, a9
def pkg_key(p):
    # C:\Windows\SystemApps\<package>\...
    parts = norm(p).split(os.sep)
    return os.path.join(*parts[:4]) if len(parts) >= 5 else os.path.dirname(norm(p))
def scan_sillytavern(st_root, ex, issues):
    found=[]
    for cur, ds, fs in os.walk(st_root):
        ds[:] = [d for d in ds if d not in SKIP_DIRS]
        for f in fs:
            if not f.lower().endswith('.png'): continue
            p = os.path.join(cur, f); pn = norm(p); pd = os.path.dirname(pn)
            try:
                if pn in ex['paths'] or pd in ex['dirs']: continue
                src_sha = sha_file(p)
                if src_sha in ex['shas']: continue
                with Image.open(p) as im:
                    if im.format != 'PNG': continue
                    z = alpha_stat(im)
                    if z is None: continue
                    rgba, st = z
                rel = os.path.relpath(p, st_root).replace('\\','/').lower()
                if rel.startswith('default/content/seraphina/'): grp='new_char_expressions'
                elif rel.startswith('default/content/'): grp='new_char_card'
                elif rel.startswith('public/img/default-expressions/'): grp='new_reaction_small'
                elif rel.startswith('public/img/'): grp='new_ui_logo'
                else: grp='new_other_art'
                found.append({'path': p, 'rel': rel, 'sha': src_sha, 'stat': st, 'group': grp})
            except Exception as e:
                issues.append('st_scan_error:%s:%s' % (os.path.basename(p), repr(e)[:80]))
    found.sort(key=lambda r: (GROUPS_PRIMARY.index(r['group']) if r['group'] in GROUPS_PRIMARY else 99, r['rel']))
    return found
def scan_windows_pngs(base, ex, png_count):
    rows=[]
    for cur, ds, fs in os.walk(base):
        for f in fs:
            if not f.lower().endswith('.png'): continue
            png_count[0] += 1
            p = os.path.join(cur, f)
            try:
                sz = os.path.getsize(p)
                if sz > 40_000_000: continue
                with Image.open(p) as im:
                    w, h = im.size
                    if w < 4 or h < 4: continue
                    if not ('A' in im.getbands() or 'transparency' in im.info): continue
                    hist = im.convert('RGBA').getchannel('A').histogram()
                    u = sum(1 for x in hist if x > 0)
                    lo = next((i for i, x in enumerate(hist) if x > 0), 255)
                    if not (lo < 255 and u > 1): continue
                    pn = norm(p); sh = sha_file(p); pd = os.path.dirname(pn)
                    rows.append({'p': p, 'sha': sh, 'dir': pd, 'dir_used': pd in ex['dirs'], 'sha_used': sh in ex['shas'],
                                 'pkg': pkg_key(p), 'w': w, 'h': h, 'bytes': sz, 'uniq': u,
                                 'lo': lo, 'full_pct': round(hist[255]/(w*h)*100,4), 'zero_pct': round(hist[0]/(w*h)*100,4),
                                 'partial_pct': round((w*h-hist[255]-hist[0])/(w*h)*100,4)})
            except Exception: pass
    return rows
def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--st-root', required=True, help='local SillyTavern checkout root (not recorded in tracked outputs)')
    args=ap.parse_args()
    t0=time.time(); issues=[]
    ex, a9 = load_exclusions()
    print('[exclusion] paths=%d shas=%d dirs=%d raw_shas=%d old45=%s' % (len(ex['paths']),len(ex['shas']),len(ex['dirs']),len(ex['raw_shas']),ex['old45']))
    # ---- primary group: SillyTavern default assets
    st = scan_sillytavern(args.st_root, ex, issues)
    print('[primary] candidates=%d groups=%s' % (len(st), dict(collections.Counter(x['group'] for x in st))))
    assert len(st)==61 and set(x['group'] for x in st)==set(GROUPS_PRIMARY), 'primary selection changed from pre-registered 61'
    # ---- supplementary group: fresh Windows SystemApps packages
    win_png=[0]; t1=time.time()
    sysres = scan_windows_pngs(r'C:\Windows\SystemResources', ex, win_png)
    sysapps = scan_windows_pngs(r'C:\Windows\SystemApps', ex, win_png)
    print('[windows] png=%d varying=%d sysres=%d sysapps=%d secs=%.1f' % (win_png[0], len(sysres)+len(sysapps), len(sysres), len(sysapps), time.time()-t1))
    used_pkgs = set(pkg_key(d) for d in ex['dirs'] if norm(d).startswith(os.path.normcase(r'C:\Windows\SystemApps') + os.sep))
    def aspect_ok(r):
        return max(r['w']/r['h'], r['h']/r['w']) <= 8.0
    fresh=[r for r in sysapps if (not r['dir_used']) and (not r['sha_used']) and r['pkg'] not in used_pkgs
           and not r['pkg'].endswith(os.sep+'shared') and r['w']*r['h']>=150000 and 'contrast' not in os.path.basename(r['p']).lower() and aspect_ok(r)]
    bypkg=collections.defaultdict(list)
    for r in fresh: bypkg[r['pkg']].append(r)
    picks=[]; seen=set()
    for pk in sorted(bypkg):
        pick=sorted(bypkg[pk], key=lambda r:(-r['bytes'], r['p'].lower()))[0]
        if pick['sha'] in seen: continue
        seen.add(pick['sha']); picks.append(pick)
    print('[supplementary] fresh_pkg_candidates=%d pkgs=%d picks=%d' % (len(fresh), len(bypkg), len(picks)))
    for r in picks: print('   pick', os.path.basename(r['p']), r['w'], r['h'], r['bytes'], 'uniq', r['uniq'])
    assert len(picks)==13, 'supplementary selection changed from pre-registered 13'
    # ---- write raw layouts and anonymous items
    items=[]; manifest_items=[]
    def emit(item_id, set_name, group, src_path, src_sha, stat, rgba):
        w,h=stat['w'],stat['h']; px=w*h
        alpha_plane=rgba[...,3].copy(); rgb=rgba[...,:3].copy()
        i420,nv12=i420_from_rgb(rgb)
        rawbytes={'rgba32':rgba.tobytes(),'rgb24':rgb.tobytes(),'alpha':alpha_plane.tobytes(),'i420':i420,'nv12':nv12,'yuva420p':i420+alpha_plane.tobytes()}
        d=os.path.join(BUILD,'raw',item_id); os.makedirs(d,exist_ok=True)
        layouts={}
        for name,data in rawbytes.items():
            p=os.path.join(d,name+'.raw'); open(p,'wb').write(data)
            layouts[name]={'path':'raw/%s/%s.raw'%(item_id,name),'bytes':len(data),'sha256':sha_bytes(data)}
        assert layouts['rgba32']['bytes']==px*4 and layouts['rgb24']['bytes']==px*3 and layouts['alpha']['bytes']==px
        cw,ch=(w+1)//2,(h+1)//2; assert layouts['i420']['bytes']==px+2*cw*ch and layouts['nv12']['bytes']==px+2*cw*ch and layouts['yuva420p']['bytes']==2*px+2*cw*ch
        alpha_stat_out={k:stat[k] for k in ['alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','alpha_mean_abs_dh','alpha_mean_abs_dv']}
        row=dict(id=item_id,set=set_name,group=group,width=w,height=h,pixels=px,source_mode=stat['source_mode'],source_format=stat['format'],**alpha_stat_out,
                 rgba32_bytes=layouts['rgba32']['bytes'],rgba32_sha256=layouts['rgba32']['sha256'],rgb24_bytes=layouts['rgb24']['bytes'],rgb24_sha256=layouts['rgb24']['sha256'],
                 alpha_bytes=layouts['alpha']['bytes'],alpha_sha256=layouts['alpha']['sha256'],i420_bytes=layouts['i420']['bytes'],i420_sha256=layouts['i420']['sha256'],
                 nv12_bytes=layouts['nv12']['bytes'],nv12_sha256=layouts['nv12']['sha256'],yuva420p_bytes=layouts['yuva420p']['bytes'],yuva420p_sha256=layouts['yuva420p']['sha256'],
                 source_sha256=src_sha,source_folder_used_before=0,source_sha_used_before=0)
        items.append(row)
        manifest_items.append(dict(row, source={'path':src_path,'bytes':os.path.getsize(src_path),'sha256':src_sha}, layouts=layouts))
    for i, c in enumerate(st):
        item_id='r10a%02d'%i; set_name='primary_st_default'
        with Image.open(c['path']) as im: z=alpha_stat(im)
        assert z is not None and z[1]['w']==c['stat']['w']
        emit(item_id, set_name, c['group'], c['path'], c['sha'], z[1], z[0])
    for i, c in enumerate(picks):
        item_id='r10u%02d'%i; set_name='supplementary_sysui_fresh'
        with Image.open(c['p']) as im: z=alpha_stat(im)
        assert z is not None and z[1]['w']==c['w']
        emit(item_id, set_name, 'new_sysui_fresh', c['p'], c['sha'], z[1], z[0])
    print('[raw] emitted %d items, %.1f s' % (len(items), time.time()-t0))
    # ---- validations
    v=dict(schema='qoi-next-round10-newdata-v1', primary=len(st), supplementary=len(picks), total=len(items), issues=issues)
    src_shas=[x['source_sha256'] for x in items]
    v['source_sha_unique']=len(set(src_shas)); v['cross_item_source_sha_dups']=len(src_shas)-len(set(src_shas))
    v['source_sha_in_used']=sum(1 for s in src_shas if s in ex['shas'])
    v['source_path_in_used']=sum(1 for m in manifest_items if norm(m['source']['path']) in ex['paths'])
    v['source_dir_in_used']=sum(1 for m in manifest_items if os.path.dirname(norm(m['source']['path'])) in ex['dirs'])
    v['all_alpha_varying']=all(x['alpha_min']<255 and x['alpha_unique']>1 for x in items)
    v['old45_source_shas_present_in_new']=len(set(src_shas) & ex['shas'])
    # reread raw files and verify stored sha/size
    bad_raw=[]; cross=collections.Counter()
    for m in manifest_items:
        for name,l in m['layouts'].items():
            p=os.path.join(BUILD,l['path'])
            if os.path.getsize(p)!=l['bytes'] or sha_file(p)!=l['sha256']: bad_raw.append((m['id'],name))
            cross[(name,l['sha256'])]+=1
    v['raw_files_checked']=sum(len(m['layouts']) for m in manifest_items); v['raw_bad']=bad_raw
    v['cross_item_raw_duplicates']={name: sum(1 for (n,s),c in cross.items() if n==name and c>1) for name in ['rgba32','i420','nv12','yuva420p']}
    v['raw_sha_in_old_raw']=sum(1 for m in manifest_items for name in ('rgba32','i420','nv12','yuva420p') if m['layouts'][name]['sha256'] in ex['raw_shas'])
    # ensure old45 raw hashes not reused as new raw
    a9raw=set()
    for r in a9:
        for lay in ('rgba32','yuva420p','i420','rgb24'):
            p=r[lay]
            if os.path.exists(os.path.join(ROOT,p)): a9raw.add(sha_file(os.path.join(ROOT,p)))
    v['old45_existing_raw_sha_hits']=sum(1 for m in manifest_items for name in ('rgba32','i420','nv12','yuva420p') if m['layouts'][name]['sha256'] in a9raw)
    if not (v['source_sha_unique']==len(items) and v['source_sha_in_used']==0 and v['source_path_in_used']==0 and v['source_dir_in_used']==0 and v['all_alpha_varying'] and not bad_raw and not issues and v['old45_source_shas_present_in_new']==0 and v['old45_existing_raw_sha_hits']==0): v['passed']=False
    else: v['passed']=True
    assert v['passed'], v
    # ---- write tracked anonymous CSV / JSON
    cols=['id','set','group','width','height','pixels','source_mode','source_format','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','alpha_mean_abs_dh','alpha_mean_abs_dv','rgba32_bytes','rgba32_sha256','rgb24_bytes','rgb24_sha256','alpha_bytes','alpha_sha256','i420_bytes','i420_sha256','nv12_bytes','nv12_sha256','yuva420p_bytes','yuva420p_sha256','source_sha256','source_folder_used_before','source_sha_used_before']
    with open(os.path.join(RES,'newdata_items.csv'),'w',encoding='utf-8',newline='') as f:
        w=csv.DictWriter(f,fieldnames=cols); w.writeheader(); [w.writerow(r) for r in items]
    # ignored local manifest (paths allowed here only)
    man=dict(schema='qoi-next-round10-newdata-local-v1', note='IGNORED local manifest with source paths; do not copy source names/paths to tracked reports.',
             conversions={'rgba32':'straight RGBA R,G,B,A; Pillow decode, no ICC; raw W*H*4',
                          'i420':'BT.601 limited integer from straight RGB; Y=((66R+129G+25B+128)>>8)+16; U=((-38R-74G+112B+128)>>8)+128; V=((112R-94G-18B+128)>>8)+128; 2x2 box average edge padded; Y|U|V',
                          'yuva420p':'i420 + full-res straight alpha plane A (row-major W*H)',
                          'nv12':'same Y/U/V samples; Y|interleaved UV', 'rgb24':'RGBA RGB channels only diagnostic'}, groups
             ={g:{'set':next(x['set'] for x in items if x['group']==g),'items':sum(1 for x in items if x['group']==g)} for g in sorted(set(x['group'] for x in items))},
             items=manifest_items)
    json.dump(man,open(os.path.join(BUILD,'newdata_manifest.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    # items TSV for round9 baseline_alpha tool (id category group width height pixels rgba_path i420_path)
    with open(os.path.join(BUILD,'newdata_items.tsv'),'w',encoding='utf-8',newline='') as f:
        f.write('id\tcategory\tgroup\twidth\theight\tpixels\trgba_path\ti420_path\trgba32_sha256\n')
        for m in manifest_items:
            f.write('%s\talpha_new_holdout\t%s\t%d\t%d\t%d\t%s\t%s\t%s\n' % (m['id'],m['group'],m['width'],m['height'],m['pixels'],
                    os.path.relpath(os.path.join(BUILD,m['layouts']['rgba32']['path']), ROOT).replace('\\','/'),os.path.relpath(os.path.join(BUILD,m['layouts']['i420']['path']), ROOT).replace('\\','/'),m['layouts']['rgba32']['sha256']) )
    # inventory + stats
    useddirs_sysapps=used_pkgs
    inv=dict(exclusion=dict(used_paths=len(ex['paths']),used_source_shas=len(ex['shas']),used_source_dirs=len(ex['dirs']),per_manifest_sources=ex['per_manifest_sources'],old45=ex['old45'],old45_source_mapping='27 r9a + 15 corpus names (8 real+7 synthetic) + 3 round8 ids all found in historical manifests/corpus'),
             windows=dict(png_files_scanned=win_png[0],alpha_varying_total=len(sysres)+len(sysapps),systemresources=dict(alpha_varying=len(sysres),unused_dir_new_sha=sum(1 for r in sysres if not r['dir_used'] and not r['sha_used'])),systemapps=dict(alpha_varying=len(sysapps),unused_dir_new_sha=sum(1 for r in sysapps if not r['dir_used'] and not r['sha_used']),unused_dirs=len(set(r['dir'] for r in sysapps if not r['dir_used'] and not r['sha_used'])),fresh_pkg_rule_candidates=len(fresh),fresh_pkgs=len(bypkg),picked=len(picks)),rule='SystemApps: dir unused & sha unused & package root unused & not Shared & pixels>=150000 & no contrast & aspect<=8; largest bytes per package; dedupe across packages by sha; 13 picks'),
             groups={g:dict(items=sum(1 for x in items if x['group']==g),pixels=sum(x['pixels'] for x in items if x['group']==g),sets=sorted(set(x['set'] for x in items if x['group']==g))) for g in sorted(set(x['group'] for x in items))})
    for g,d in inv['groups'].items():
        rr=[x for x in items if x['group']==g]
        d.update(widths=sorted(set(x['width'] for x in rr)),heights=sorted(set(x['height'] for x in rr)),
                 alpha_unique_min=min(x['alpha_unique'] for x in rr),alpha_unique_max=max(x['alpha_unique'] for x in rr),
                 zero_pct_min=min(x['alpha_zero_pct'] for x in rr),zero_pct_max=max(x['alpha_zero_pct'] for x in rr),
                 full_pct_min=min(x['alpha_full_pct'] for x in rr),full_pct_max=max(x['alpha_full_pct'] for x in rr),
                 partial_pct_min=min(x['alpha_partial_pct'] for x in rr),partial_pct_max=max(x['alpha_partial_pct'] for x in rr))
    inv['total_pixels']=sum(x['pixels'] for x in items); inv['total_rgba32_bytes']=sum(x['rgba32_bytes'] for x in items); inv['total_yuva420p_bytes']=sum(x['yuva420p_bytes'] for x in items)
    json.dump(inv,open(os.path.join(RES,'newdata_stats.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    json.dump(v,open(os.path.join(RES,'newdata_validation.json'),'w',encoding='utf-8'),ensure_ascii=False,indent=1)
    # tiny TSV for later stages (anonymous, relative to worktree root)
    with open(os.path.join(BUILD,'newdata_anon.tsv'),'w',encoding='utf-8',newline='') as f:
        f.write('id\tset\tgroup\twidth\theight\tpixels\trgba32\ti420\tyuva420p\tsource_sha256\n')
        for m in manifest_items:
            f.write('\t'.join([m['id'],m['set'],m['group'],str(m['width']),str(m['height']),str(m['pixels']),
                os.path.join(BUILD,m['layouts']['rgba32']['path']).replace('\\','/'),os.path.join(BUILD,m['layouts']['i420']['path']).replace('\\','/'),
                os.path.join(BUILD,m['layouts']['yuva420p']['path']).replace('\\','/'),m['source_sha256']])+'\n')
    print(json.dumps({'primary':len(st),'supplementary':len(picks),'total':len(items),'total_pixels':inv['total_pixels'],'validation_passed':v['passed'],'issues':issues,'secs':round(time.time()-t0,1)},ensure_ascii=False))
if __name__ == '__main__': main()
