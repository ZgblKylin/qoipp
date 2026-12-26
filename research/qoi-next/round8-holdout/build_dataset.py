#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Build the round-8 fresh holdout set (ignored bin/ only for raw data).

Reads:  bin/qoi-next-research/data/round6/{manifest,source_inventory}.json and
        bin/qoi-next-research/data/round7/{manifest,new_roots.json} (to exclude every source used by round6/round7)
        OneDrive Pictures (photos/games/screens, unused files only)
        bin/qoi-next-research/data/round8/cua_windows/* (optional fresh CUA captures supplied by lead)
Writes: bin/qoi-next-research/data/round8/raw/{photos,games,screens,windows}/*.raw
        bin/qoi-next-research/data/round8/{manifest.json,streams.tsv} (IGNORED; local names)
        research/qoi-next/round8-holdout/results/{dataset_stats.json,dataset_items.csv} (anonymous)
No source file is modified; no project file outside research/qoi-next/round8-holdout is written."""
import csv, hashlib, json, sys, time
from collections import Counter
from datetime import datetime, timezone
from pathlib import Path
import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R6 = ROOT / 'bin/qoi-next-research/data/round6'
R7 = ROOT / 'bin/qoi-next-research/data/round7'
R8 = ROOT / 'bin/qoi-next-research/data/round8'
RAW = R8 / 'raw'
RES = HERE / 'results'
EXTS = {'.png', '.jpg', '.jpeg', '.webp', '.bmp', '.jfif'}
RAW_DIR = {'photo': 'photos', 'game': 'games', 'window': 'windows', 'screen': 'screens'}
PICS = Path(r'E:\OneDrive\Pictures')

CONV_I420 = ('Dataset preparation only (not codec behavior). BT.601 limited-range integer approximation '
             'from rgb24: Y=((66R+129G+25B+128)>>8)+16; U=((-38R-74G+112B+128)>>8)+128; '
             'V=((112R-94G-18B+128)>>8)+128; clip 0..255. Chroma: 2x2 box average '
             '(sum+2)>>2 after edge-padding odd w/h. Layout Y | U | V; cw=ceil(w/2), ch=ceil(h/2).')
CONV_NV12 = 'Same Y and chroma samples as i420; layout Y | interleaved UV (u0,v0,u1,v1,...).'
CONV_RGB24 = ('8-bit interleaved RGB24, row-major top-down. Source RGB (PNG/JPEG decoded with Pillow, no ICC transform). '
              'If alpha varies: straight alpha composited over RGB(32,36,43) as a diagnostic only (item flagged alpha_varying).')

INV = json.loads((R6 / 'source_inventory.json').read_text(encoding='utf-8'))
M6 = json.loads((R6 / 'manifest.json').read_text(encoding='utf-8'))
M7 = json.loads((R7 / 'manifest.json').read_text(encoding='utf-8'))
USED_PATHS = set(); USED_SHA = set(); USED_RAW_SHA = set()
for m in (M6, M7):
    for it in m['items']:
        s = it.get('source', {})
        if s.get('path'):
            try: USED_PATHS.add(str(Path(s['path']).resolve()).lower())
            except OSError: USED_PATHS.add(str(s['path']).lower())
        if s.get('sha256'): USED_SHA.add(s['sha256'])
        for lay in ('rgb24', 'i420', 'nv12'):
            if lay in it.get('layouts', {}): USED_RAW_SHA.add(it['layouts'][lay]['sha256'])
SEEN_SRC_SHA = set()
SEEN_RAW_SHA = set()
PI = [0]
pool_path = None

OLD_PHOTO_GROUPS = [
    ('p_root', 'photo_root', 2), ('p_cny2010', 'photo_g2010', 2), ('p_dali2013', 'photo_g2013', 2),
    ('p_nat2014_c', 'photo_g2014a', 1), ('p_nat2014_f', 'photo_g2014b', 1), ('p_cny2016', 'photo_g2016', 2),
    ('p_yuquan2011', 'photo_g2011', 1), ('p_class', 'photo_gclass', 1), ('p_tonghai', 'photo_gtonghai', 1),
    ('p_xilongtan', 'photo_gxilongtan', 1), ('p_amp', 'photo_gamp', 1), ('p_cats', 'photo_gcats', 1),
]

def sha256_file(p: Path):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()

def hkey(s: str):
    return hashlib.sha1(s.encode('utf-8')).hexdigest()

def raw_info(p: Path):
    return {'path': str(p.relative_to(R8)).replace('\\', '/'), 'bytes': p.stat().st_size, 'sha256': sha256_file(p)}

def is_used_path(p: Path):
    try: return str(p.resolve()).lower() in USED_PATHS
    except OSError: return False

def parent_used(p: Path):
    """Whether the direct source folder was already sampled by round6/round7 (source-level independence caveat)."""
    par = str(p.parent.resolve()).lower()
    used_parents = set(str(Path(x).parent).lower() for x in USED_PATHS)
    return par in used_parents

USED_PARENTS = None

def folder_overlap(p: Path):
    try: return str(p.parent.resolve()).lower() in USED_PARENTS
    except OSError: return False

def i420_from_rgb(rgb: np.ndarray):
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

def load_pixels_and_alpha(path: Path):
    with Image.open(path) as im:
        mode = im.mode
        bands = im.getbands()
        has_alpha = ('A' in bands) or ('transparency' in im.info)
        alpha_stats = {'mode': mode, 'has_alpha': has_alpha}
        alpha_varying = False
        if has_alpha:
            rgba = np.asarray(im.convert('RGBA'), dtype=np.uint8)
            a = rgba[..., 3]
            alpha_stats.update({'alpha_min': int(a.min()), 'alpha_max': int(a.max()),
                                'alpha_nonopaque': int((a < 255).sum()), 'alpha_zero': int((a == 0).sum()),
                                'alpha_pixels': int(a.size), 'alpha_nonopaque_frac': float((a < 255).mean())})
            alpha_varying = bool(a.min() < 255)
            if alpha_varying:
                av = rgba[..., 3:4].astype(np.uint32); rgbv = rgba[..., :3].astype(np.uint32)
                bg = np.array([32, 36, 43], dtype=np.uint32)
                rgb = ((rgbv * av + bg * (255 - av) + 127) // 255).astype(np.uint8)
                alpha_stats['flattened_diagnostic'] = True
            else:
                rgb = rgba[..., :3].copy()
        else:
            rgb = np.asarray(im.convert('RGB'), dtype=np.uint8)
    return np.ascontiguousarray(rgb), alpha_stats, alpha_varying

def open_info(p: Path):
    try:
        with Image.open(p) as im:
            return {'name': p.name, 'w': im.width, 'h': im.height, 'mode': im.mode, 'path': p}
    except Exception:
        return None

def order_candidates(pool, n):
    chosen = []; chosen_idx = set(); dims = set()
    for i, x in enumerate(pool):
        if len(chosen) >= n: break
        k = (x['w'], x['h'])
        if k in dims and len(pool) > n: continue
        chosen.append(x); chosen_idx.add(i); dims.add(k)
    for i, x in enumerate(pool):
        if len(chosen) >= n: break
        if i not in chosen_idx: chosen.append(x); chosen_idx.add(i)
    rest = [x for i, x in enumerate(pool) if i not in chosen_idx]
    return chosen + rest

def add_image_item(items, rid, category, group, src_path: Path, src_kind: str, layouts, extra=None,
                   pre_sha=None, loaded=None):
    src_sha = pre_sha or sha256_file(src_path)
    if src_sha in USED_SHA: raise RuntimeError('source duplicates round6/7: ' + src_sha)
    if src_sha in SEEN_SRC_SHA: raise RuntimeError('source duplicates within round8: ' + src_sha)
    if loaded is None:
        loaded = load_pixels_and_alpha(src_path)
    rgb, astat, alpha_varying = loaded
    h, w = rgb.shape[:2]
    rawdir = RAW / RAW_DIR[category]; rawdir.mkdir(parents=True, exist_ok=True)
    files = {}
    p_rgb = rawdir / (rid + '_rgb24.raw'); rgb.tofile(p_rgb); files['rgb24'] = raw_info(p_rgb)
    if 'i420' in layouts or 'nv12' in layouts:
        i420, nv12 = i420_from_rgb(rgb)
        if 'i420' in layouts:
            p = rawdir / (rid + '_i420.raw'); p.write_bytes(i420); files['i420'] = raw_info(p)
        if 'nv12' in layouts:
            p = rawdir / (rid + '_nv12.raw'); p.write_bytes(nv12); files['nv12'] = raw_info(p)
    assert files['rgb24']['bytes'] == w * h * 3
    for lay, f in files.items():
        if f['sha256'] in USED_RAW_SHA: raise RuntimeError('raw duplicates round6/7 raw: ' + rid + ' ' + lay)
        if f['sha256'] in SEEN_RAW_SHA: raise RuntimeError('raw duplicates within round8: ' + rid + ' ' + lay)
    assert len(set(f['sha256'] for f in files.values())) == len(files), 'layout raw sha collision ' + rid
    for f in files.values(): SEEN_RAW_SHA.add(f['sha256'])
    item = {'id': rid, 'category': category, 'group': group, 'width': w, 'height': h, 'pixels': w * h,
            'has_alpha': bool(astat.get('has_alpha')), 'alpha_varying': bool(alpha_varying), 'alpha': astat,
            'source': {'kind': src_kind, 'path': str(src_path), 'bytes': src_path.stat().st_size, 'sha256': src_sha},
            'layouts': files}
    if extra: item.update(extra)
    items.append(item); SEEN_SRC_SHA.add(src_sha)
    print('[item]', rid, category, group, f'{w}x{h}', 'alpha_varying=' + str(alpha_varying), 'layouts=' + ','.join(files.keys()), flush=True)
    return item

def new_photo_pool(dirp: Path, kind: str):
    files = sorted([p for p in dirp.rglob('*') if p.is_file() and p.suffix.lower() in EXTS], key=lambda p: hkey(str(p.relative_to(dirp)).replace('\\', '/')))
    out = []
    for p in files:
        info = open_info(p)
        if info is None: continue
        w, h = info['w'], info['h']; px = w * h; mode = info['mode']
        ok = False
        if kind == 'camroll':
            ok = mode in ('RGB', 'RGBA') and w >= h and 2_000_000 <= px <= 25_000_000
        elif kind == 'training':
            ok = mode in ('RGB', 'RGBA') and 2_000_000 <= px <= 25_000_000
        elif kind == 'wallpaper':
            ok = mode == 'RGB' and px >= 3_000_000
        elif kind == 'friends':
            ok = mode in ('RGB', 'RGBA') and px >= 5_000_000
        elif kind == 'selfie':
            ok = mode in ('RGB', 'RGBA') and px >= 2_000_000
        else:
            ok = mode in ('RGB', 'RGBA') and px >= 4_000_000
        if ok:
            out.append(info)
            if kind == 'camroll' and len(out) >= 30: break
    return out

def screen_candidates(dirp: Path, flt: str, n: int):
    files = sorted([p for p in dirp.rglob('*') if p.is_file() and p.suffix.lower() in EXTS], key=lambda p: hkey(str(p.relative_to(dirp)).replace('\\', '/')))
    entries = []; seen = set()
    for p in files:
        info = open_info(p)
        if info is None: continue
        w, h = info['w'], info['h']
        if flt == 'snip' and not (w >= 600 and h >= 300 and w * h >= 400_000): continue
        if flt == 'desktop4k' and not (w >= 3000 and h >= 2000): continue
        sh = sha256_file(p)
        if sh in USED_SHA or sh in seen: continue
        info['sha256'] = sh; entries.append(info); seen.add(sh)
    if flt == 'snip': entries = order_candidates(entries, n)
    return entries

def pick_photo(items, pool, how_many, rid_prefix, group, src_kind, label, folder_label):
    got = 0
    for x in order_candidates(pool, how_many):
        if got >= how_many: break
        p = x.get('path') or (pool_path / x['name'])
        sh = sha256_file(p)
        if sh in USED_SHA or sh in SEEN_SRC_SHA: continue
        loaded = load_pixels_and_alpha(p)
        if loaded[2]:
            print('[skip-alpha-varying-photo]', label, x['name'], flush=True); continue
        rid = f'{rid_prefix}{PI[0]:02d}'
        add_image_item(items, rid, 'photo', group, p, src_kind, ['rgb24', 'i420'],
                       {'photo_origin': label, 'source_folder_reused': folder_overlap(p)}, pre_sha=sh, loaded=loaded)
        PI[0] += 1; got += 1
    if got < how_many: raise SystemExit(f'not enough photos for {label}: {got}/{how_many}')
    return got

def main():
    t0 = time.time()
    RES.mkdir(parents=True, exist_ok=True); RAW.mkdir(parents=True, exist_ok=True)
    global USED_PARENTS, pool_path
    USED_PARENTS = set(str(Path(x).parent).lower() for x in USED_PATHS)
    new_roots = json.loads((R7 / 'new_roots.json').read_text(encoding='utf-8'))
    items = []
    cua_duplicates = []
    # ---------- photos A: next unused file from the 12 round6 folders (same-folder different-file caveat) ----------
    for g, label, n in OLD_PHOTO_GROUPS:
        inv = INV['photos'][g]; dirp = Path(inv['dir'])
        files = [x for x in inv['files'] if 'error' not in x and not is_used_path(dirp / x['name'])]
        if g == 'p_root':
            pool = [x for x in files if x['mode'] in ('RGB', 'RGBA') and x['w'] >= x['h'] and x['w'] * x['h'] >= 1_500_000]
        else:
            maxpix = max(x['w'] * x['h'] for x in files)
            pool = [x for x in files if x['w'] * x['h'] >= 0.5 * maxpix]
        if len(pool) < 1: pool = files
        pool.sort(key=lambda x: hkey(x['name']))
        pool_path = dirp
        pick_photo(items, pool, 1, 'r8photo', label, 'photo_image', g, label)
    # ---------- photos B: next unused file from the 6 round7-new folders ----------
    for label, spec in new_roots['photos'].items():
        dirp = Path(spec['path']); kind = spec.get('select', 'large')
        pool = new_photo_pool(dirp, kind)
        if len(pool) < 1: raise SystemExit(f'not enough new photos for {label}: {len(pool)}')
        pool_path = dirp
        pick_photo(items, pool, 1, 'r8photo', label, 'photo_image', label, label)
    # ---------- photos C: 4 from Selfie folder (never sampled by round6/round7) ----------
    selfie_dir = PICS / 'Selfie'; pool_path = selfie_dir
    spool = new_photo_pool(selfie_dir, 'selfie')
    pick_photo(items, spool, 4, 'r8photo', 'photo_selfie8', 'photo_image', 'selfie8', 'selfie8')
    # ---------- photos D: 2 more unused Camera Roll photos ----------
    cam_dir = PICS / 'Camera Roll'; pool_path = cam_dir
    cpool = new_photo_pool(cam_dir, 'camroll')
    pick_photo(items, cpool, 2, 'r8photo', 'photo_camroll8', 'photo_image', 'camroll8', 'camroll8')
    # ---------- games: 4 unused per game0..game3 ----------
    gi = 0
    for g in ('game0', 'game1', 'game2', 'game3'):
        inv = INV['games'][g]; base = Path(inv['sub']) if inv['sub'] else Path(inv['dir'])
        pool = [x for x in (inv['shots'] or inv['top']) if 'error' not in x and not is_used_path(base / x['name'])]
        pool.sort(key=lambda x: hkey(x['name']))
        got = 0
        for x in order_candidates(pool, 4):
            if got >= 4: break
            p = base / x['name']; sh = sha256_file(p)
            if sh in USED_SHA or sh in SEEN_SRC_SHA: continue
            loaded = load_pixels_and_alpha(p)
            rid = f'r8game{gi:02d}'
            add_image_item(items, rid, 'game', g, p, 'game_screenshot', ['rgb24', 'i420', 'nv12'],
                           {'game_label': g, 'source_folder_reused': folder_overlap(p)}, pre_sha=sh, loaded=loaded)
            gi += 1; got += 1
        if got < 4: raise SystemExit(f'not enough games for {g}: {got}/4')
    # ---------- screen: next 8 unused from each legacy screenshot folder ----------
    si = 0
    screen_specs = [('screen_snip8', PICS / 'Screenshots', 'snip', 8),
                    ('screen_desktop4k8', PICS / '屏幕快照', 'desktop4k', 8)]
    for label, dirp, flt, n in screen_specs:
        entries = screen_candidates(dirp, flt, n)
        got = 0
        for x in entries:
            if got >= n: break
            sh = x['sha256']
            if sh in USED_SHA or sh in SEEN_SRC_SHA: continue
            p = x['path']
            rid = f'r8screen{si:02d}'
            add_image_item(items, rid, 'screen', label, p, 'screen_capture_legacy_png', ['rgb24', 'i420'],
                           {'screen_kind': flt, 'source_folder_reused': folder_overlap(p)}, pre_sha=sh)
            si += 1; got += 1
        if got < n: raise SystemExit(f'not enough screens for {label}: {got}/{n}')
    # ---------- fresh CUA windows (lead-supplied; dedupe by sha256 against round6/7) ----------
    wi = 0; cua_seen = 0
    for cua_dir in [R8 / 'cua_windows_r8', R8 / 'cua_windows']:
        if not cua_dir.is_dir(): continue
        meta = {}
        for mf in sorted(cua_dir.glob('capture_meta*.json')):
            try:
                raw_meta = json.loads(mf.read_text(encoding='utf-8'))
                if isinstance(raw_meta, dict) and isinstance(raw_meta.get('files'), list): raw_meta = raw_meta['files']
                for e in raw_meta:
                    if isinstance(e, dict) and e.get('file'): meta[e['file']] = e
            except Exception as e:
                print('[cua-meta-warn]', mf.name, str(e)[:100], flush=True)
        cfiles = sorted([p for p in cua_dir.iterdir() if p.is_file() and p.suffix.lower() in EXTS], key=lambda p: hkey(p.name))
        for p in cfiles:
            cua_seen += 1
            sh = sha256_file(p)
            if sh in USED_SHA:
                cua_duplicates.append({'file': p.name, 'sha256': sh, 'reason': 'sha256 equals a round6/round7 source file'})
                print('[cua-duplicate-skip]', p.name, 'sha256 matches round6/round7', flush=True); continue
            if sh in SEEN_SRC_SHA:
                cua_duplicates.append({'file': p.name, 'sha256': sh, 'reason': 'sha256 duplicate within round8'})
                print('[cua-duplicate-skip]', p.name, 'sha256 duplicate within round8', flush=True); continue
            rid = f'r8win{wi:02d}'
            m = meta.get(p.name, {})
            add_image_item(items, rid, 'window', 'window_cua_r8', p, 'window_screenshot_cua_r8', ['rgb24', 'i420'],
                           {'app_class': m.get('app', m.get('app_class', m.get('class', 'unknown'))), 'cua_capture_dir': cua_dir.name}, pre_sha=sh)
            wi += 1
    # ---------- ordering + stats ----------
    order = {'window': 0, 'screen': 1, 'game': 2, 'photo': 3}
    items.sort(key=lambda x: (order[x['category']], x['id']))
    def agg(sel):
        its = [it for it in items if sel(it)]
        return {'items': len(its), 'pixels': sum(it['pixels'] for it in its),
                'raw_bytes': {lay: sum(it['layouts'][lay]['bytes'] for it in its if lay in it['layouts']) for lay in ('rgb24', 'i420', 'nv12')},
                'layout_items': {lay: sum(1 for it in its if lay in it['layouts']) for lay in ('rgb24', 'i420', 'nv12')}}
    category_stats = {c: agg(lambda it, c=c: it['category'] == c) for c in ('window', 'screen', 'game', 'photo')}
    group_stats = {}
    for it in items:
        g = group_stats.setdefault(it['group'], {'category': it['category'], 'items': 0, 'pixels': 0, 'layouts': {}, 'alpha_varying': 0})
        g['items'] += 1; g['pixels'] += it['pixels']; g['alpha_varying'] += int(it['alpha_varying'])
        for lay in it['layouts']: g['layouts'][lay] = g['layouts'].get(lay, 0) + 1
    dim_stats = {}
    for it in items:
        d = f"{it['width']}x{it['height']}"
        dd = dim_stats.setdefault(d, {'items': 0, 'categories': {}, 'pixels': 0})
        dd['items'] += 1; dd['pixels'] += it['pixels']; dd['categories'][it['category']] = dd['categories'].get(it['category'], 0) + 1
    alpha_items = [{'id': it['id'], 'category': it['category'], 'group': it['group'], 'width': it['width'], 'height': it['height'],
                    'alpha': it['alpha'], 'alpha_varying': it['alpha_varying']} for it in items if it['has_alpha'] or it['alpha_varying']]
    alpha_summary = {'items_with_alpha_channel': sum(1 for it in items if it['has_alpha']),
                     'items_alpha_varying': sum(1 for it in items if it['alpha_varying']), 'by_category': {}}
    for it in items:
        if it['has_alpha']:
            c = alpha_summary['by_category'].setdefault(it['category'], {'with_alpha_channel': 0, 'alpha_varying': 0})
            c['with_alpha_channel'] += 1; c['alpha_varying'] += int(it['alpha_varying'])
    reused = sum(1 for it in items if it.get('source_folder_reused'))
    overlap = {'source_sha_intersection_round6_7': len(SEEN_SRC_SHA & USED_SHA),
               'source_files_checked': len(SEEN_SRC_SHA),
               'raw_sha_intersection_round6_7': len(SEEN_RAW_SHA & USED_RAW_SHA),
               'raw_files_checked': len(SEEN_RAW_SHA),
               'path_intersection_round6_7': sum(1 for it in items if str(Path(it['source']['path']).resolve()).lower() in USED_PATHS),
               'source_folder_shared_with_round6_7_items': reused,
               'source_folder_new_items': len(items) - reused,
               'by_category_shared_folder': dict(Counter(it['category'] for it in items if it.get('source_folder_reused')))}
    gaps = {
        'auto': '没有新的独立 auto 片段：round6 已用 7 相机×10 帧（70 项，唯一一份采集）；本轮在 bin/ 与常见用户视频/下载目录及仓库中未找到其他 h265/hevc/fovs 素材。不得把已用 70 帧当留出；auto 留出缺口。',
        'window_cua': ('round8 收到 lead 新抓 CUA 窗口候选 ' + str(cua_seen) + ' 张（bin/qoi-next-research/data/round8/cua_windows_r8）；按源文件 sha256 去重后纳入 ' + str(wi) + ' 张，跳过重复 ' + str(len(cua_duplicates)) + ' 张（与 round6/round7 源文件同哈希，不计入）。另有 3 个应用因审批超时未抓，不重试；window 类仅 ' + str(wi) + ' 张，覆盖有限。') if wi else '未收到 lead 新抓 CUA 窗口；本轮 window 类缺口，screen 类为未用的历史截图（不是新 CUA 窗口）',
        'screen_legacy': 'screen 为两个历史截图文件夹中 round6+round7 均未用过的 16 张屏幕截图（8 张可变尺寸 + 8 张 3840x2400）；与新 CUA 窗口分开统计，不冒充 window_cua。',
        'alpha': '源图带 alpha 通道时与 round7 相同：仅当 alpha 变化时在 RGB(32,36,43) 上扁平化并标注 alpha_varying（仅诊断，不是 alpha 无损）；alpha=255 的 RGBA 直接用 RGB。',
        'photo_folders': '照片来自 round6/7 已用文件夹的下一批未用文件（同文件夹不同文件，来源级独立性有限）以及少量从未用过的图片文件夹额外文件；全部源文件 sha 与旧集无交集，详见 overlap 与每项 source_folder_reused。',
    }
    generated = datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    manifest = {'schema': 'qoi-next-holdout-v2', 'round': 8, 'generated_utc': generated,
                'note': 'IGNORED local-only holdout manifest. Contains local source names/paths; do not copy into research reports.',
                'root': str(R8), 'raw_root': 'raw',
                'conversions': {'rgb24': CONV_RGB24, 'i420': CONV_I420, 'nv12': CONV_NV12},
                'counts': {'items': len(items), 'by_category': category_stats, 'by_group': group_stats, 'by_dimensions': dim_stats,
                           'total_pixels': sum(it['pixels'] for it in items),
                           'total_raw_bytes': sum(f['bytes'] for it in items for f in it['layouts'].values())},
                'alpha_summary': alpha_summary, 'alpha_items': alpha_items, 'gaps': gaps,
                'overlap_check': overlap,
                'cua_candidates_seen': cua_seen, 'cua_duplicates_skipped': cua_duplicates,
                'items': items}
    (R8 / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding='utf-8')
    with open(RES / 'dataset_items.csv', 'w', newline='', encoding='utf-8') as f:
        wr = csv.writer(f)
        wr.writerow(['id', 'category', 'group', 'width', 'height', 'pixels', 'has_alpha', 'alpha_varying', 'source_folder_reused',
                     'rgb24_bytes', 'i420_bytes', 'nv12_bytes', 'rgb24_sha256', 'i420_sha256', 'nv12_sha256'])
        for it in items:
            l = it['layouts']
            wr.writerow([it['id'], it['category'], it['group'], it['width'], it['height'], it['pixels'], int(it['has_alpha']), int(it['alpha_varying']),
                         int(bool(it.get('source_folder_reused'))),
                         l.get('rgb24', {}).get('bytes', ''), l.get('i420', {}).get('bytes', ''), l.get('nv12', {}).get('bytes', ''),
                         l.get('rgb24', {}).get('sha256', ''), l.get('i420', {}).get('sha256', ''), l.get('nv12', {}).get('sha256', '')])
    with open(R8 / 'streams.tsv', 'w', newline='', encoding='utf-8') as f:
        wr = csv.writer(f, delimiter='\t', lineterminator='\n')
        wr.writerow(['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'raw_path', 'bytes', 'sha256'])
        for it in items:
            for lay in ('rgb24', 'i420', 'nv12'):
                if lay in it['layouts']:
                    L = it['layouts'][lay]; rel = str((R8 / L['path']).relative_to(ROOT)).replace('\\', '/')
                    wr.writerow([it['id'], it['category'], it['group'], lay, it['width'], it['height'], it['pixels'], rel, L['bytes'], L['sha256']])
    stats = {'schema': 'qoi-next-holdout-stats-v2', 'round': 8, 'generated_utc': generated, 'items': len(items),
             'by_category': category_stats, 'by_group': group_stats, 'by_dimensions': dim_stats,
             'alpha_summary': alpha_summary, 'alpha_items': alpha_items, 'gaps': gaps,
             'overlap_check': overlap, 'cua_candidates_seen': cua_seen,
             'cua_duplicates_skipped_count': len(cua_duplicates),
             'total_pixels': manifest['counts']['total_pixels'], 'total_raw_bytes': manifest['counts']['total_raw_bytes'],
             'conversions': manifest['conversions']}
    (RES / 'dataset_stats.json').write_text(json.dumps(stats, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[done]', len(items), 'items in', round(time.time() - t0, 1), 's')
    print('[counts]', json.dumps({c: {'items': v['items'], 'pixels': v['pixels'], 'layout_items': v['layout_items']} for c, v in category_stats.items()}))
    print('[alpha]', json.dumps(alpha_summary))
    print('[overlap]', json.dumps(overlap))

if __name__ == '__main__':
    main()
