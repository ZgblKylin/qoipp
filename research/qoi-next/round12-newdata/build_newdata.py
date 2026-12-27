#!/usr/bin/env python3
"""Round12 natural holdout: materialize straight RGBA/i420/alpha/YUVA raw + tracked anonymous metadata."""
from __future__ import annotations
import csv, hashlib, json, os
from collections import Counter
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round12-newdata'
RES = ROOT / 'research' / 'qoi-next' / 'round12-newdata' / 'results'
RES.mkdir(exist_ok=True)

def sha_bytes(b): return hashlib.sha256(b).hexdigest()
def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for c in iter(lambda: f.read(1 << 20), b''): h.update(c)
    return h.hexdigest()

def i420_from_rgb(rgb):
    R=rgb[...,0].astype(np.int32); G=rgb[...,1].astype(np.int32); B=rgb[...,2].astype(np.int32)
    Y=((((66*R+129*G+25*B+128)>>8)+16).clip(0,255)).astype(np.uint8)
    U=((((-38*R-74*G+112*B+128)>>8)+128).clip(0,255)).astype(np.uint8)
    V=(((((112*R-94*G-18*B+128)>>8)+128)).clip(0,255)).astype(np.uint8)
    h,w=rgb.shape[:2]; cw,ch=(w+1)//2,(h+1)//2
    if w&1: U=np.pad(U,((0,0),(0,1)),mode='edge'); V=np.pad(V,((0,0),(0,1)),mode='edge')
    if h&1: U=np.pad(U,((0,1),(0,0)),mode='edge'); V=np.pad(V,((0,1),(0,0)),mode='edge')
    Uc=((U.reshape(ch,2,cw,2).astype(np.int32).sum(axis=(1,3))+2)>>2).astype(np.uint8)
    Vc=((V.reshape(ch,2,cw,2).astype(np.int32).sum(axis=(1,3))+2)>>2).astype(np.uint8)
    return Y.tobytes()+Uc.tobytes()+Vc.tobytes()

def main():
    sel = json.loads((BUILD/'selection_frozen.json').read_text(encoding='utf-8'))['items']
    ex = json.loads((BUILD/'exclusions.json').read_text(encoding='utf-8'))
    forbidden = set(ex['union_forbidden_shas']); old_paths = set(ex['source_paths']); old_parents = set(ex['source_parents'])
    items = []; manifest_items = []; allraw = {}; issues = []
    for s in sel:
        src = s['path']; iid = s['id']
        assert sha_file(src) == s['source_sha256']
        im = Image.open(src); assert im.format == 'PNG' and im.size == (s['w'], s['h'])
        rgba = np.asarray(im.convert('RGBA'), dtype=np.uint8).copy()
        h, w = rgba.shape[:2]; px = w*h; a = rgba[...,3]
        assert int(a.min()) < 255 and int(np.unique(a).size) > 1
        assert int(len(np.unique(rgba.reshape(-1,4), axis=0))) == s['K_rgba']
        rgb = rgba[...,:3].copy(); alpha = rgba[...,3].copy()
        i420 = i420_from_rgb(rgb); yuva = i420 + alpha.tobytes()
        raw = {'rgba32': rgba.tobytes(), 'i420': i420, 'alpha': alpha.tobytes(), 'yuva420p': yuva}
        cw, ch = (w+1)//2, (h+1)//2; cn = cw*ch
        assert len(raw['rgba32'])==px*4 and len(raw['alpha'])==px and len(raw['i420'])==px+2*cn and len(raw['yuva420p'])==px+2*cn+px
        d = BUILD/'raw'/iid; d.mkdir(parents=True, exist_ok=True); layouts = {}
        for name, data in raw.items():
            fp = d/(name+'.raw'); fp.write_bytes(data)
            layouts[name] = {'path': str(fp.relative_to(ROOT)).replace('\\','/'), 'bytes': len(data), 'sha256': sha_bytes(data)}
            assert sha_file(fp) == sha_bytes(data)
            allraw.setdefault(name, []).append(layouts[name]['sha256'])
        # straight-alpha hidden-RGB preservation check: RGB of alpha==0 pixels must equal source hidden RGB SHA
        hidden = rgba[a==0][:,:3].tobytes()
        assert sha_bytes(hidden) == s['hidden_rgb_sha256']
        assert len(hidden) == s['hidden_transparent_pixels']*3
        assert layouts['alpha']['bytes'] == px and layouts['rgba32']['bytes'] == px*4
        it = {'id': iid, 'category': s['category'], 'family': s['family'], 'w': w, 'h': h, 'pixels': px,
              'K_rgba': s['K_rgba'], 'K_rgb': s['K_rgb'], 'source_mode': s['source_mode'], 'alpha_min': s['alpha_min'], 'alpha_max': s['alpha_max'], 'alpha_unique': s['alpha_unique'],
              'alpha_zero_pct': s['alpha_zero_pct'], 'alpha_full_pct': s['alpha_full_pct'], 'alpha_partial_pct': s['alpha_partial_pct'], 'png_bytes': s['bytes'], 'source_sha256': s['source_sha256'], 'layouts': layouts}
        items.append(it); manifest_items.append({'id': iid, 'category': s['category'], 'family': s['family'], 'path': src, 'width': w, 'height': h, 'pixels': px, 'K_rgba': s['K_rgba'], 'K_rgb': s['K_rgb'], 'source_mode': s['source_mode'], 'source_sha256': s['source_sha256'], 'alpha_min': s['alpha_min'], 'alpha_max': s['alpha_max'], 'alpha_unique': s['alpha_unique'], 'alpha_zero_pct': s['alpha_zero_pct'], 'alpha_full_pct': s['alpha_full_pct'], 'alpha_partial_pct': s['alpha_partial_pct'], 'hidden_transparent_pixels': s['hidden_transparent_pixels'], 'hidden_nonzero_rgb_pixels': s['hidden_nonzero_rgb_pixels'], 'hidden_unique_rgb': s['hidden_unique_rgb'], 'hidden_rgb_sha256': s['hidden_rgb_sha256'], 'layouts': layouts})
    # tracked items csv
    cols = ['id','category','family','width','height','pixels','K_rgba','K_rgb','source_mode','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','png_bytes','source_sha256']
    for n in ['rgba32','i420','alpha','yuva420p']: cols += [n+'_bytes', n+'_sha256']
    with (RES/'r12_items.csv').open('w', encoding='utf-8', newline='') as f:
        wr = csv.writer(f); wr.writerow(cols)
        for it in items:
            row = [it['id'],it['category'],it['family'],it['w'],it['h'],it['pixels'],it['K_rgba'],it['K_rgb'],it['source_mode'],it['alpha_min'],it['alpha_max'],it['alpha_unique'],it['alpha_zero_pct'],it['alpha_full_pct'],it['alpha_partial_pct'],it['png_bytes'],it['source_sha256']]
            for n in ['rgba32','i420','alpha','yuva420p']: row += [it['layouts'][n]['bytes'], it['layouts'][n]['sha256']]
            wr.writerow(row)
    # validation
    src_shas = [x['source_sha256'] for x in items]; src_paths = [os.path.normcase(os.path.normpath(x['path'])) for x in manifest_items]; src_parents = [os.path.normcase(os.path.dirname(os.path.normpath(x['path']))) for x in manifest_items]
    v = {'schema': 'qoi-next-round12-newdata-validation-v1', 'total': len(items), 'raw_files': sum(len(x['layouts']) for x in items), 'raw_bad': []}
    for it in items:
        for n, l in it['layouts'].items():
            fp = ROOT/l['path']; b = fp.read_bytes()
            if len(b) != l['bytes'] or sha_bytes(b) != l['sha256']: v['raw_bad'].append(it['id']+':'+n)
    v['source_sha_in_union_forbidden'] = len(set(src_shas) & forbidden)
    v['source_path_in_historical'] = len(set(src_paths) & old_paths)
    v['source_parent_in_historical'] = len(set(src_parents) & old_parents)
    v['source_shas_unique'] = len(set(src_shas)); v['source_parents_unique'] = len(set(src_parents))
    v['raw_sha_in_historical_count'] = {n: len(set(vals) & forbidden) for n, vals in allraw.items()}
    v['cross_item_raw_dups'] = {n: len(vals)-len(set(vals)) for n, vals in allraw.items()}
    v['all_alpha_varying'] = all(it['alpha_min'] < 255 and it['alpha_unique'] > 1 for it in items)
    v['hidden_rgb_preserved_all'] = True
    v['hidden_nonzero_rgb_pixels_total'] = sum(x['hidden_nonzero_rgb_pixels'] for x in manifest_items)
    v['hidden_unique_rgb_total'] = sum(x['hidden_unique_rgb'] for x in manifest_items)
    v['passed'] = bool(not v['raw_bad'] and v['source_sha_in_union_forbidden']==0 and v['source_path_in_historical']==0 and v['source_parent_in_historical']==0 and v['source_shas_unique']==len(items) and v['source_parents_unique']==len(items) and all(x==0 for x in v['raw_sha_in_historical_count'].values()) and all(x==0 for x in v['cross_item_raw_dups'].values()) and v['all_alpha_varying'])
    (RES/'r12_validation.json').write_text(json.dumps(v, indent=1), encoding='utf-8')
    # ignored local manifest
    (BUILD/'newdata_manifest.json').write_text(json.dumps({'schema':'qoi-next-round12-local-manifest-v1','note':'IGNORED; local paths; do not copy to tracked.','items':manifest_items}, indent=1, ensure_ascii=False), encoding='utf-8')
    # upstream TSV
    with (BUILD/'newdata_items.tsv').open('w', encoding='utf-8', newline='') as f:
        f.write('id\tcategory\tgroup\twidth\theight\tpixels\trgba_path\ti420_path\trgba32_sha256\n')
        for m in manifest_items:
            f.write('\t'.join([m['id'],m['category'],m['family'],str(m['width']),str(m['height']),str(m['pixels']),m['layouts']['rgba32']['path'],m['layouts']['i420']['path'],m['layouts']['rgba32']['sha256']])+'\n')
    with (BUILD/'newdata_anon.tsv').open('w', encoding='utf-8', newline='') as f:
        f.write('id\tbucket\tsource_type\twidth\theight\tpixels\tK_rgba\trgba32\ti420\talpha\tyuva420p\tsource_sha256\n')
        for m in manifest_items:
            f.write('\t'.join([m['id'],m['category'],m['family'],str(m['width']),str(m['height']),str(m['pixels']),str(m['K_rgba'])]+[m['layouts'][k]['path'] for k in ['rgba32','i420','alpha','yuva420p']]+[m['source_sha256']])+'\n')
    print('built', len(items), 'items; validation passed=', v['passed'])
    print(json.dumps(v, indent=1))
    for it in items:
        print(it['id'], it['category'], it['family'], it['w'], it['h'], it['pixels'], 'bytes', {k: it['layouts'][k]['bytes'] for k in it['layouts']})
if __name__ == '__main__': main()
