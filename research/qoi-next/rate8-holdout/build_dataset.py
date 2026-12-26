#!/usr/bin/env python3
"""Build the round-7 independent holdout set (ignored bin/ only for raw data).

Reads:  bin/qoi-next-research/data/round6/{manifest,source_inventory}.json (to exclude used files)
        bin/qoi-next-research/data/round7/new_roots.json (ignored local mapping for unused folders)
        bin/qoi-next-research/data/round7/cua_windows/hwin00_*.jpg (one fresh CUA capture)
        E:/OneDrive/Pictures (photos/games/screens, see ignored mapping files)
Writes: bin/qoi-next-research/data/round7/raw/{photos,games,windows,screens}/*.raw
        bin/qoi-next-research/data/round7/{manifest.json,streams.tsv}  (IGNORED; local names)
        research/qoi-next/rate8-holdout/results/{holdout_items.csv,dataset_stats.json} (anonymous)
No source file is modified; no project file outside research/qoi-next/rate8-holdout is written."""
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
RAW = R7 / 'raw'
RES = HERE / 'results'
EXTS = {'.png', '.jpg', '.jpeg', '.webp', '.bmp', '.jfif'}
RAW_DIR = {'photo': 'photos', 'game': 'games', 'window': 'windows', 'screen': 'screens'}

CONV_I420 = ('Dataset preparation only (not codec behavior). BT.601 limited-range integer approximation '
             'from rgb24: Y=((66R+129G+25B+128)>>8)+16; U=((-38R-74G+112B+128)>>8)+128; '
             'V=((112R-94G-18B+128)>>8)+128; clip 0..255. Chroma: 2x2 box average '
             '(sum+2)>>2 after edge-padding odd w/h. Layout Y | U | V; cw=ceil(w/2), ch=ceil(h/2).')
CONV_NV12 = 'Same Y and chroma samples as i420; layout Y | interleaved UV (u0,v0,u1,v1,...).'
CONV_RGB24 = ('8-bit interleaved RGB24, row-major top-down. Source RGB (PNG/JPEG decoded with Pillow, no ICC transform). '
              'If alpha varies: straight alpha composited over RGB(32,36,43) as a diagnostic only (item flagged alpha_varying).')

INV = json.loads((R6 / 'source_inventory.json').read_text(encoding='utf-8'))
M6 = json.loads((R6 / 'manifest.json').read_text(encoding='utf-8'))
USED_PATHS = set()
USED_SHA = set()
for it in M6['items']:
    s = it.get('source', {})
    if s.get('path'): USED_PATHS.add(str(Path(s['path']).resolve()).lower())
    if s.get('sha256'): USED_SHA.add(s['sha256'])
SEEN_SRC_SHA = set()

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
    return {'path': str(p.relative_to(R7)).replace('\\', '/'), 'bytes': p.stat().st_size, 'sha256': sha256_file(p)}

def is_used(p: Path):
    try: return str(p.resolve()).lower() in USED_PATHS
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
    """Round6-style distinct dimension preference, then the rest in the same hash order."""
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
    if src_sha in USED_SHA: raise RuntimeError('source duplicates round6: ' + src_sha)
    if src_sha in SEEN_SRC_SHA: raise RuntimeError('source duplicates round7: ' + src_sha)
    if loaded is None:
        rgb, astat, alpha_varying = load_pixels_and_alpha(src_path)
    else:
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
        else:
            ok = mode in ('RGB', 'RGBA') and px >= 4_000_000
        if ok:
            out.append(info)
            if kind == 'camroll' and len(out) >= 24: break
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

def main():
    t0 = time.time()
    RES.mkdir(parents=True, exist_ok=True)
    new_roots = json.loads((R7 / 'new_roots.json').read_text(encoding='utf-8'))
    items = []
    # ---------- photos from the 12 round6 folders, next unused files by the same hash order ----------
    pi = 0
    for g, label, n in OLD_PHOTO_GROUPS:
        inv = INV['photos'][g]; dirp = Path(inv['dir'])
        files = [x for x in inv['files'] if 'error' not in x and not is_used(dirp / x['name'])]
        if g == 'p_root':
            pool = [x for x in files if x['mode'] in ('RGB', 'RGBA') and x['w'] >= x['h'] and x['w'] * x['h'] >= 1_500_000]
        else:
            maxpix = max(x['w'] * x['h'] for x in files)
            pool = [x for x in files if x['w'] * x['h'] >= 0.5 * maxpix]
        if len(pool) < n: pool = files
        pool.sort(key=lambda x: hkey(x['name']))
        got = 0
        for x in order_candidates(pool, n):
            if got >= n: break
            p = dirp / x['name']; sh = sha256_file(p)
            if sh in USED_SHA or sh in SEEN_SRC_SHA: continue
            loaded = load_pixels_and_alpha(p)
            if loaded[2]:
                print('[skip-alpha-varying-photo]', g, x['name'], flush=True); continue
            rid = f'hphoto{pi:02d}'
            add_image_item(items, rid, 'photo', label, p, 'photo_image', ['rgb24', 'i420'], {'photo_label': g}, pre_sha=sh, loaded=loaded)
            pi += 1; got += 1
        if got < n: raise SystemExit(f'not enough old photos for {g}: {got}/{n}')
    # ---------- photos from unused folders (see ignored new_roots.json) ----------
    for label, spec in new_roots['photos'].items():
        dirp = Path(spec['path']); n = int(spec['count']); kind = spec.get('select', 'large')
        pool = new_photo_pool(dirp, kind)
        if len(pool) < n: raise SystemExit(f'not enough new photos for {label}: {len(pool)}<{n}')
        got = 0
        for x in order_candidates(pool, n):
            if got >= n: break
            p = x['path']; sh = sha256_file(p)
            if sh in USED_SHA or sh in SEEN_SRC_SHA: continue
            loaded = load_pixels_and_alpha(p)
            if loaded[2]:
                print('[skip-alpha-varying-photo]', label, x['name'], flush=True); continue
            rid = f'hphoto{pi:02d}'
            add_image_item(items, rid, 'photo', label, p, 'photo_image', ['rgb24', 'i420'], {'photo_label': label}, pre_sha=sh, loaded=loaded)
            pi += 1; got += 1
        if got < n: raise SystemExit(f'not enough new photos after alpha filter for {label}: {got}/{n}')
    # ---------- games: 4 unused per game0..game3 ----------
    gi = 0
    for g in ('game0', 'game1', 'game2', 'game3'):
        inv = INV['games'][g]; base = Path(inv['sub']) if inv['sub'] else Path(inv['dir'])
        pool = [x for x in (inv['shots'] or inv['top']) if 'error' not in x and not is_used(base / x['name'])]
        pool.sort(key=lambda x: hkey(x['name']))
        got = 0
        for x in order_candidates(pool, 4):
            if got >= 4: break
            p = base / x['name']; sh = sha256_file(p)
            if sh in USED_SHA or sh in SEEN_SRC_SHA: continue
            loaded = load_pixels_and_alpha(p)
            rid = f'hgame{gi:02d}'
            add_image_item(items, rid, 'game', g, p, 'game_screenshot', ['rgb24', 'i420', 'nv12'], {'game_label': g}, pre_sha=sh, loaded=loaded)
            gi += 1; got += 1
        if got < 4: raise SystemExit(f'not enough games for {g}: {got}/4')
    # ---------- window: the one fresh CUA capture of round7 ----------
    metas = json.loads((R7 / 'cua_windows' / 'capture_meta_r7.json').read_text(encoding='utf-8'))
    assert len(metas) == 1, 'expected exactly one fresh CUA capture'
    meta = metas[0]; wp = R7 / 'cua_windows' / meta['file']
    sh = sha256_file(wp); assert sh == meta['sha256'] and sh not in USED_SHA
    add_image_item(items, 'hwin00', 'window', 'window_cua_r7', wp, 'window_screenshot_cua_r7', ['rgb24', 'i420'],
                   {'app_class': 'chat_assistant'}, pre_sha=sh)
    # ---------- screen: legacy desktop screenshots from unused OneDrive folders ----------
    si = 0
    for label, spec in new_roots['screens'].items():
        dirp = Path(spec['path']); n = int(spec['count']); flt = spec['filter']
        entries = screen_candidates(dirp, flt, n)
        got = 0
        for x in entries:
            if got >= n: break
            sh = x['sha256']
            if sh in USED_SHA or sh in SEEN_SRC_SHA: continue
            p = x['path']
            rid = f'hscreen{si:02d}'
            add_image_item(items, rid, 'screen', label, p, 'screen_capture_legacy_png', ['rgb24', 'i420'], {'screen_kind': flt}, pre_sha=sh)
            si += 1; got += 1
        if got < n: raise SystemExit(f'not enough screens for {label}: {got}/{n}')
    items.sort(key=lambda x: (['window', 'screen', 'game', 'photo'].index(x['category']), x['id']))
    # ---------- stats ----------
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
    gaps = {
        'auto': 'round6 已用全部 7 相机×10 帧（70 项）；round7 未包含 auto，不得把 auto 结果称为独立留出。',
        'window_cua': 'round7 仅新增 1 张 CUA 窗口截图（hwin00，DeepSeek Harness 窗口）；批量新抓取在委派会话受 CUA 自动审批拒绝，未继续。',
        'screen_legacy': 'screen 类为 OneDrive Pictures 下两个 round6 未用截图文件夹的 16 张历史屏幕截图（8 张可变尺寸截图 + 8 张 3840x2400 桌面截图）；内容含桌面 UI/游戏画面，不是新采集的 CUA window 类；单独统计，不冒充 window_cua。',
        'alpha': 'RGBA/RGBA 变体按 round6 相同规则在 RGB(32,36,43) 上扁平化，仅作诊断并标注 alpha_varying；不是 alpha 无损结论。',
        'photos_new_folders': '新增 6 个 round6 未用文件夹（匿名 photo_newA..F，映射仅在本 ignored manifest 的 groups.photo_folder_map 中）。',
    }
    generated = datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    photo_folder_map = {label: INV['photos'][g]['dir'] for g, label, n in OLD_PHOTO_GROUPS}
    for label, spec in new_roots['photos'].items(): photo_folder_map[label] = spec['path']
    screen_folder_map = {label: spec['path'] for label, spec in new_roots['screens'].items()}
    manifest = {'schema': 'qoi-next-holdout-v1', 'generated_utc': generated,
                'note': 'IGNORED local-only holdout manifest. Contains local source names/paths; do not copy into research reports.',
                'root': str(R7), 'raw_root': 'raw',
                'conversions': {'rgb24': CONV_RGB24, 'i420': CONV_I420, 'nv12': CONV_NV12},
                'counts': {'items': len(items), 'by_category': category_stats, 'by_group': group_stats, 'by_dimensions': dim_stats,
                           'total_pixels': sum(it['pixels'] for it in items),
                           'total_raw_bytes': sum(f['bytes'] for it in items for f in it['layouts'].values())},
                'alpha_summary': alpha_summary, 'alpha_items': alpha_items, 'gaps': gaps,
                'groups': {'game_labels': {g: INV['games'][g]['dir'] for g in ('game0', 'game1', 'game2', 'game3')},
                           'photo_folder_map': photo_folder_map, 'screen_folder_map': screen_folder_map,
                           'capture_meta_r7': meta},
                'round6_overlap_check': {'source_sha_intersection': len(SEEN_SRC_SHA & USED_SHA), 'source_files_checked': len(SEEN_SRC_SHA)},
                'items': items}
    (R7 / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding='utf-8')
    with open(RES / 'holdout_items.csv', 'w', newline='', encoding='utf-8') as f:
        wr = csv.writer(f)
        wr.writerow(['id', 'category', 'group', 'width', 'height', 'pixels', 'has_alpha', 'alpha_varying',
                     'rgb24_bytes', 'i420_bytes', 'nv12_bytes', 'rgb24_sha256', 'i420_sha256', 'nv12_sha256'])
        for it in items:
            l = it['layouts']
            wr.writerow([it['id'], it['category'], it['group'], it['width'], it['height'], it['pixels'], int(it['has_alpha']), int(it['alpha_varying']),
                         l.get('rgb24', {}).get('bytes', ''), l.get('i420', {}).get('bytes', ''), l.get('nv12', {}).get('bytes', ''),
                         l.get('rgb24', {}).get('sha256', ''), l.get('i420', {}).get('sha256', ''), l.get('nv12', {}).get('sha256', '')])
    # ignored stream index for baseline / rate8-codec (paths relative to ROOT)
    with open(R7 / 'streams.tsv', 'w', newline='', encoding='utf-8') as f:
        wr = csv.writer(f, delimiter='\t', lineterminator='\n')
        wr.writerow(['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'raw_path', 'bytes', 'sha256'])
        for it in items:
            for lay in ('rgb24', 'i420', 'nv12'):
                if lay in it['layouts']:
                    L = it['layouts'][lay]; rel = str((R7 / L['path']).relative_to(ROOT)).replace('\\', '/')
                    wr.writerow([it['id'], it['category'], it['group'], lay, it['width'], it['height'], it['pixels'], rel, L['bytes'], L['sha256']])
    stats = {'schema': 'qoi-next-holdout-stats-v1', 'generated_utc': generated, 'items': len(items),
             'by_category': category_stats, 'by_group': group_stats, 'by_dimensions': dim_stats,
             'alpha_summary': alpha_summary, 'alpha_items': alpha_items, 'gaps': gaps,
             'total_pixels': manifest['counts']['total_pixels'], 'total_raw_bytes': manifest['counts']['total_raw_bytes'],
             'round6_overlap_check': manifest['round6_overlap_check'], 'conversions': manifest['conversions']}
    (RES / 'dataset_stats.json').write_text(json.dumps(stats, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[done]', len(items), 'items in', round(time.time() - t0, 1), 's')
    print('[counts]', json.dumps({c: {'items': v['items'], 'pixels': v['pixels'], 'layout_items': v['layout_items']} for c, v in category_stats.items()}))
    print('[alpha]', json.dumps(alpha_summary))
    print('[overlap]', manifest['round6_overlap_check'])

if __name__ == '__main__':
    main()
