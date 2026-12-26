#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Build the round-9 new-alpha mini holdout (ignored bin/qoi-next-research/data/round9/alpha only).
All selected source files are alpha-varying and must not have been used by round6/7/8 or the round3 corpus inventory
(source sha256 + path double exclusion). Writes anonymous results under research/qoi-next/round9-newdata/results/.
"""
import csv, hashlib, json, os, sys, time
from datetime import datetime, timezone
from pathlib import Path
from collections import Counter
import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
DATA = ROOT / 'bin/qoi-next-research/data'
R9 = DATA / 'round9'
OUT = R9 / 'alpha'
RES = HERE / 'results'
PICS = Path(r'E:\OneDrive\Pictures')
SR = Path(r'C:\Windows\SystemResources')
SA = Path(r'C:\Windows\SystemApps')
EXTS = {'.png', '.webp'}

USED_PATHS = set(); USED_SHA = set()
for rd in ('round6', 'round7', 'round8'):
    m = json.loads((DATA / rd / 'manifest.json').read_text(encoding='utf-8'))
    for it in m['items']:
        s = it.get('source', {})
        if s.get('path'): USED_PATHS.add(str(Path(s['path']).resolve()).lower())
        if s.get('sha256'): USED_SHA.add(s['sha256'].lower())
for r in csv.DictReader(open(ROOT / 'research/qoi-next/corpus/results/inventory.csv', encoding='utf-8')):
    if r.get('source'):
        try: USED_PATHS.add(str(Path(r['source']).resolve()).lower())
        except OSError: USED_PATHS.add(r['source'].lower())
    if r.get('source_sha256'): USED_SHA.add(r['source_sha256'].lower())
USED_DIRS = set(str(Path(p).parent) for p in USED_PATHS)

def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for c in iter(lambda: f.read(1 << 20), b''): h.update(c)
    return h.hexdigest()

def alpha_info(im):
    rgba = np.asarray(im.convert('RGBA'), dtype=np.uint8)
    a = rgba[..., 3].astype(np.int32)
    lo = int(a.min()); hi = int(a.max()); uniq = int(len(np.unique(a)))
    if lo >= 255 or uniq <= 1: return None
    dh = float(np.abs(a[:, 1:] - a[:, :-1]).mean()) if a.shape[1] > 1 else 0.0
    dv = float(np.abs(a[1:, :] - a[:-1, :]).mean()) if a.shape[0] > 1 else 0.0
    return rgba, {'w': int(im.width), 'h': int(im.height), 'mode': im.mode, 'format': im.format,
                  'alpha_min': lo, 'alpha_max': hi, 'alpha_unique': uniq,
                  'alpha_zero_pct': round(float((a == 0).mean()) * 100.0, 4),
                  'alpha_full_pct': round(float((a == 255).mean()) * 100.0, 4),
                  'alpha_partial_pct': round(float(((a > 0) & (a < 255)).mean()) * 100.0, 4),
                  'alpha_mean_abs_dh': round(dh, 4), 'alpha_mean_abs_dv': round(dv, 4)}

def i420_from_rgb(rgb):
    h, w = rgb.shape[:2]
    R = rgb[..., 0].astype(np.int32); G = rgb[..., 1].astype(np.int32); B = rgb[..., 2].astype(np.int32)
    Y = ((((66 * R + 129 * G + 25 * B + 128) >> 8) + 16).clip(0, 255)).astype(np.uint8)
    U = ((((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128).clip(0, 255)).astype(np.uint8)
    V = ((((112 * R - 94 * G - 18 * B + 128) >> 8) + 128).clip(0, 255)).astype(np.uint8)
    cw, ch = (w + 1) // 2, (h + 1) // 2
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

def is_eligible(p):
    try:
        if str(p.resolve()).lower() in USED_PATHS: return None
        if sha_file(p) in USED_SHA: return None
        with Image.open(p) as im:
            z = alpha_info(im)
            if z is None: return None
            rgba, st = z
            return {'path': p, 'sha': sha_file(p), 'rgba': rgba, 'stat': st,
                    'src_dir': str(p.parent.resolve()).lower(), 'src_dir_used': str(p.parent.resolve()).lower() in USED_DIRS}
    except Exception:
        return None

def choose_one_per_dir(d):
    cands = []
    for p in sorted(Path(d).iterdir()):
        if p.is_file() and p.suffix.lower() in EXTS:
            z = is_eligible(p)
            if z: cands.append(z)
    cands.sort(key=lambda z: (-z['path'].stat().st_size, z['path'].name))
    return cands[:1]

def main():
    t0 = time.time()
    OUT.mkdir(parents=True, exist_ok=True); RES.mkdir(parents=True, exist_ok=True)
    groups = {}
    # --- 1. new art alpha: unused folder E:\OneDrive\Pictures\AI娘 (4 alpha-varying RGBA illustrations) ---
    art_folder = PICS / 'AI娘'; sel = []
    for p in sorted(art_folder.rglob('*')):
        if p.is_file() and p.suffix.lower() in ('.png', '.webp'):
            z = is_eligible(p)
            if z: sel.append(z)
    sel.sort(key=lambda z: str(z['path']))
    assert len(sel) == 4, ('AI娘 alpha-varying count', len(sel))
    groups['new_art_alpha'] = ('photo_like_illustration', sel)

    # --- 2. new small sprites: unused folder E:\OneDrive\Pictures\罗小黑 (30x30 alpha-varying sprites) ---
    sp_folder = PICS / '罗小黑'; pool = []
    for p in sorted(sp_folder.rglob('*')):
        if p.is_file() and p.suffix.lower() in ('.png', '.webp'):
            z = is_eligible(p)
            if z: pool.append(z)
    pool.sort(key=lambda z: hashlib.sha1(str(z['path'].relative_to(sp_folder)).replace('\\', '/').encode('utf-8')).hexdigest())
    assert len(pool) >= 8, ('sprite pool', len(pool))
    groups['new_sprite_small'] = ('sprite_30x30', pool[:8])

    # --- 3. small transparent logo with continuous alpha (unused folder E:\OneDrive\Pictures\菜谱) ---
    logo_folder = PICS / '菜谱'; lpool = []
    for p in sorted(logo_folder.rglob('*')):
        if p.is_file() and p.suffix.lower() in ('.png', '.webp'):
            z = is_eligible(p)
            if z: lpool.append(z)
    assert len(lpool) == 1, ('logo alpha-varying count', len(lpool))
    groups['new_logo_small'] = ('web_asset_logo', lpool)

    # --- 4. Windows SystemResources: one largest alpha-varying PNG from each NEW source folder ---
    new_sysres_dirs = [
        SR / 'Windows.UI.Shell' / 'Images',
        SR / 'Windows.UI.AccountsControl' / 'Images',
        SR / 'Windows.SystemToast.CapabilityAccess' / 'Images',
        SR / 'Windows.SystemToast.PresenceSensing.OnLookerDetection' / 'Images',
        SR / 'Windows.UI.Search' / 'Images',
        SR / 'Windows.ShellCommon.SharedResources' / 'Images',
        SR,  # root files only
    ]
    sres = []
    for d in new_sysres_dirs:
        got = choose_one_per_dir(d)
        assert len(got) == 1, ('sysres', str(d), len(got))
        sres.append(got[0])
    groups['new_sysres_alpha'] = ('windows_systemresources_new_dirs', sres)

    # --- 5. Windows SystemApps: 7 large transparent app assets from 5 distinct app dirs (not previously used) ---
    sysapps_paths = [
        SA / 'MicrosoftWindows.Client.CBS_cw5n1h2txyewy' / 'VoiceIsolation' / 'Assets' / 'oneMic.png',
        SA / 'MicrosoftWindows.Client.CBS_cw5n1h2txyewy' / 'VoiceIsolation' / 'Assets' / 'recorder.png',
        SA / 'MicrosoftWindows.Client.CBS_cw5n1h2txyewy' / 'VoiceIsolation' / 'Assets' / 'twoMics.png',
        SA / 'MicrosoftWindows.Client.CBS_cw5n1h2txyewy' / 'WindowsBackup' / 'Assets' / 'SplashScreen.scale-400.png',
        SA / 'MicrosoftWindows.Client.CoreAI_cw5n1h2txyewy' / 'AIXHost' / 'Assets' / 'ClickToDo' / 'SplashScreen.scale-400.png',
        SA / 'MicrosoftWindows.Client.CBS_cw5n1h2txyewy' / 'ProviderAssets' / 'battery-extended' / 'screenshot_dark.png',
        SA / 'MicrosoftWindows.Client.Core_cw5n1h2txyewy' / 'StartMenu' / 'Assets' / 'StartEmptyState' / 'StartEmptyState.dark.scale-400.png',
    ]
    sapp = []
    for p in sysapps_paths:
        assert p.exists(), ('sysapps missing', str(p))
        z = is_eligible(p)
        assert z is not None, ('sysapps not eligible', str(p))
        sapp.append(z)
    assert len(set(z['sha'] for z in sapp)) == len(sapp), 'duplicate sysapps sha'
    groups['new_sysapps_alpha'] = ('windows_systemapps_new', sapp)

    items = []; idx = 0; seen_sha = set(); seen_paths = set()
    for gname in ('new_art_alpha', 'new_sprite_small', 'new_logo_small', 'new_sysres_alpha', 'new_sysapps_alpha'):
        kind, zs = groups[gname]
        for z in zs:
            assert z['sha'] not in seen_sha and z['sha'] not in USED_SHA, 'source sha collision'
            assert str(z['path'].resolve()).lower() not in seen_paths and str(z['path'].resolve()).lower() not in USED_PATHS, 'source path collision'
            seen_sha.add(z['sha']); seen_paths.add(str(z['path'].resolve()).lower())
            rid = 'r9a%02d' % idx; idx += 1
            d = OUT / rid; d.mkdir(parents=True, exist_ok=True)
            rgba = np.ascontiguousarray(z['rgba']); h, w = rgba.shape[:2]
            alpha = np.ascontiguousarray(rgba[..., 3:4]).reshape(h, w)
            rgb = np.ascontiguousarray(rgba[..., :3])
            i420, nv12 = i420_from_rgb(rgb)
            yuva = i420 + alpha.tobytes()
            files = {'rgba32': rgba.tobytes(), 'rgb24': rgb.tobytes(), 'i420': i420, 'nv12': nv12,
                     'yuva420p': yuva, 'alpha': alpha.tobytes()}
            layouts = {}
            for lay, data in files.items():
                p = d / (lay + '.raw'); p.write_bytes(data)
                layouts[lay] = {'path': str(p.relative_to(R9)).replace('\\', '/'), 'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest()}
            cw, ch = (w + 1) // 2, (h + 1) // 2
            assert layouts['rgba32']['bytes'] == w * h * 4 and layouts['rgb24']['bytes'] == w * h * 3
            assert layouts['i420']['bytes'] == w * h + 2 * cw * ch and layouts['nv12']['bytes'] == w * h + 2 * cw * ch
            assert layouts['yuva420p']['bytes'] == w * h + 2 * cw * ch + w * h
            item = {'id': rid, 'category': 'alpha_new', 'group': gname, 'source_kind': kind,
                    'width': w, 'height': h, 'pixels': w * h, 'source': {'path': str(z['path']), 'sha256': z['sha'], 'bytes': z['path'].stat().st_size},
                    'source_folder_used_before': bool(z['src_dir_used']), 'alpha': z['stat'], 'layouts': layouts}
            items.append(item)
            print('[item]', rid, gname, kind, '%dx%d' % (w, h), 'alpha[min,max,unique]=', z['stat']['alpha_min'], z['stat']['alpha_max'], z['stat']['alpha_unique'], 'zero/full/partial=', z['stat']['alpha_zero_pct'], z['stat']['alpha_full_pct'], z['stat']['alpha_partial_pct'], flush=True)
    # assertions on disjointness + usage
    old_raw_shas = set(); old_src = USED_SHA
    for rd in ('round6', 'round7', 'round8'):
        m = json.loads((DATA / rd / 'manifest.json').read_text(encoding='utf-8'))
        for it in m['items']:
            for lay in it.get('layouts', {}).values(): old_raw_shas.add(lay['sha256'])
    raw_shas = [f['sha256'] for it in items for f in it['layouts'].values()]
    from collections import defaultdict as _dd
    _raw_by_sha = _dd(set)
    for it in items:
        for f in it['layouts'].values(): _raw_by_sha[f['sha256']].add(it['id'])
    _cross_dup = {k: v for k, v in _raw_by_sha.items() if len(v) > 1}
    assert not _cross_dup, ('duplicate raw sha across items', _cross_dup)
    assert not (set(raw_shas) & old_raw_shas), 'raw sha overlaps old'
    assert not (seen_sha & USED_SHA), 'source sha overlaps old'
    assert all(not it['source_folder_used_before'] for it in items), 'some source folder was used before'
    now = datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    manifest = {'schema': 'qoi-next-round9-alpha-new-v1', 'generated_utc': now,
                'note': 'IGNORED local-only manifest (source paths/names). Raw at data/round9/alpha/<id>/<layout>.raw. Do not copy local source names into research reports.',
                'excluded_used_source_paths': len(USED_PATHS), 'excluded_used_source_shas': len(USED_SHA),
                'conversions': {
                    'rgba32': '8-bit straight-alpha RGBA, interleaved R,G,B,A, row-major top-down; PNG decoded with Pillow 11.0.0 (no ICC transform). RGB channels kept as stored (not premultiplied, not alpha-flattened).',
                    'rgb24': 'RGBA32 RGB channels only (A stripped); diagnostic only, not an alpha-lossless claim.',
                    'i420': 'Dataset preparation only: Y=((66R+129G+25B+128)>>8)+16; U=((-38R-74G+112B+128)>>8)+128; V=((112R-94G-18B+128)>>8)+128 from straight RGB; 2x2 box chroma average after edge padding; layout Y|U|V.',
                    'nv12': 'Same Y/U/V samples as i420; layout Y|interleaved UV.',
                    'yuva420p': 'i420 bytes followed by full-resolution alpha plane (A = round9 alpha.raw, row-major width*height). Y/U/V from straight RGB, A unchanged straight alpha.',
                },
                'groups': {g: {'source_kind': groups[g][0], 'items': len(groups[g][1]), 'selection': (
                    'new folder, all alpha-varying files' if g == 'new_art_alpha' else
                    'new folder, 8 alpha-varying files by sha1(relpath) order' if g == 'new_sprite_small' else
                    'new folder, only alpha-varying file' if g == 'new_logo_small' else
                    'new SystemResources source dirs, largest alpha-varying PNG per dir' if g == 'new_sysres_alpha' else
                    'new SystemApps app assets, 7 diverse large alpha-varying PNGs'
                )} for g in groups},
                'overlap_check': {'source_sha_intersection_old': len(seen_sha & USED_SHA), 'raw_sha_intersection_round6_7_8': len(set(raw_shas) & old_raw_shas),
                                  'source_paths_checked': len(seen_paths), 'raw_files_checked': len(raw_shas), 'source_folders_used_before': sum(1 for it in items if it['source_folder_used_before'])},
                'items': items}
    (R9 / 'alpha_manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding='utf-8')
    # anonymous results CSV (no local paths/names)
    with open(RES / 'alpha_new_items.csv', 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['id', 'category', 'group', 'width', 'height', 'pixels', 'alpha_min', 'alpha_max', 'alpha_unique',
                    'alpha_zero_pct', 'alpha_full_pct', 'alpha_partial_pct', 'alpha_mean_abs_dh', 'alpha_mean_abs_dv',
                    'rgba32_bytes', 'rgba32_sha256', 'yuva420p_bytes', 'yuva420p_sha256', 'i420_bytes', 'i420_sha256', 'source_sha256'])
        for it in items:
            a = it['alpha']; l = it['layouts']
            w.writerow([it['id'], it['category'], it['group'], it['width'], it['height'], it['pixels'], a['alpha_min'], a['alpha_max'], a['alpha_unique'],
                        a['alpha_zero_pct'], a['alpha_full_pct'], a['alpha_partial_pct'], a['alpha_mean_abs_dh'], a['alpha_mean_abs_dv'],
                        l['rgba32']['bytes'], l['rgba32']['sha256'], l['yuva420p']['bytes'], l['yuva420p']['sha256'], l['i420']['bytes'], l['i420']['sha256'], it['source']['sha256']])
    # ignored TSVs for baseline and alpha9
    with open(R9 / 'alpha_items.tsv', 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, delimiter='\t', lineterminator='\n')
        w.writerow(['id', 'category', 'group', 'width', 'height', 'pixels', 'rgba32_path', 'i420_path', 'yuva420p_path', 'rgba32_sha256', 'i420_sha256', 'yuva420p_sha256'])
        for it in items:
            l = it['layouts']; rel = lambda k: 'bin/qoi-next-research/data/round9/alpha/' + it['id'] + '/'
            w.writerow([it['id'], it['category'], it['group'], it['width'], it['height'], it['pixels'],
                        'bin/qoi-next-research/data/round9/' + l['rgba32']['path'], 'bin/qoi-next-research/data/round9/' + l['i420']['path'],
                        'bin/qoi-next-research/data/round9/' + l['yuva420p']['path'], l['rgba32']['sha256'], l['i420']['sha256'], l['yuva420p']['sha256']])
    with open(R9 / 'alpha_streams.tsv', 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, delimiter='\t', lineterminator='\n')
        w.writerow(['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'raw_path', 'bytes', 'sha256'])
        for it in items:
            for lay in ('rgba32', 'rgb24', 'i420', 'nv12', 'yuva420p'):
                L = it['layouts'][lay]
                w.writerow([it['id'], it['category'], it['group'], lay, it['width'], it['height'], it['pixels'],
                            'bin/qoi-next-research/data/round9/' + L['path'], L['bytes'], L['sha256']])
    summary = {'schema': 'qoi-next-round9-alpha-new-stats-v1', 'generated_utc': now, 'items': len(items),
               'groups': Counter(it['group'] for it in items), 'total_pixels': sum(it['pixels'] for it in items),
               'alpha_varying_items': sum(1 for it in items if it['alpha']['alpha_unique'] > 1 and it['alpha']['alpha_min'] < 255),
               'source_sha_intersection_with_old': len(seen_sha & USED_SHA),
               'source_folders_used_before': sum(1 for it in items if it['source_folder_used_before']),
               'by_group': {}}
    for g in ('new_art_alpha', 'new_sprite_small', 'new_logo_small', 'new_sysres_alpha', 'new_sysapps_alpha'):
        rs = [it for it in items if it['group'] == g]
        summary['by_group'][g] = {'items': len(rs), 'pixels': sum(it['pixels'] for it in rs),
                                  'alpha_unique_range': [min(it['alpha']['alpha_unique'] for it in rs), max(it['alpha']['alpha_unique'] for it in rs)],
                                  'dims': [[it['width'], it['height']] for it in rs]}
    (RES / 'alpha_new_stats.json').write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[done]', len(items), 'items in', round(time.time() - t0, 1), 's; pixels', summary['total_pixels'])
    print('[summary]', json.dumps(summary, ensure_ascii=False))

if __name__ == '__main__':
    main()
