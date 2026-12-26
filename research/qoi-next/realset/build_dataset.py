#!/usr/bin/env python3
"""Build the round-6 realset (ignored bin/ only).

Reads:  bin/2026-11-03-10-02-00_fovs_1s/*.h265 (decoded by decode_auto.sh to raw/auto)
        bin/qoi-next-research/data/round6/cua_windows/win*.png
        E:/OneDrive/Pictures (games + photos, see source_inventory.json for the local mapping)
Writes: bin/qoi-next-research/data/round6/raw/{auto,windows,games,photos}/*.raw
        bin/qoi-next-research/data/round6/manifest.json  (IGNORED; contains source names)
        research/qoi-next/realset/results/dataset_stats.json / dataset_items.csv (anonymous)
No source file is modified; no project file outside research/qoi-next/realset is written.
"""
import argparse, csv, hashlib, json, math, sys, time
from datetime import datetime, timezone
from pathlib import Path
import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R6 = ROOT / 'bin/qoi-next-research/data/round6'
RAW = R6 / 'raw'
RES = HERE / 'results'
INV = json.loads((R6 / 'source_inventory.json').read_text(encoding='utf-8'))
ROOTS = json.loads((R6 / 'source_roots.json').read_text(encoding='utf-8'))  # ignored local mapping

CONV_I420 = ('Dataset preparation only (not codec behavior). BT.601 limited-range integer approximation '
             'from rgb24: Y=((66R+129G+25B+128)>>8)+16; U=((-38R-74G+112B+128)>>8)+128; '
             'V=((112R-94G-18B+128)>>8)+128; clip 0..255. Chroma: 2x2 box average '
             '(sum+2)>>2 after edge-padding odd w/h. Layout Y | U | V; cw=ceil(w/2), ch=ceil(h/2).')
CONV_NV12 = 'Same Y and chroma samples as i420; layout Y | interleaved UV (u0,v0,u1,v1,...).'
CONV_RGB24 = ('8-bit interleaved RGB24, row-major top-down. Source RGB (PNG/JPEG decoded with Pillow, no ICC transform). '
              'If alpha varies: straight alpha composited over RGB(32,36,43) as a diagnostic only (item flagged alpha_varying).')

def sha256_file(p: Path):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()

def raw_info(p: Path):
    return {'path': str(p.relative_to(R6)).replace('\\', '/'), 'bytes': p.stat().st_size, 'sha256': sha256_file(p)}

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

def hkey(s: str):
    return hashlib.sha1(s.encode('utf-8')).hexdigest()

def load_pixels_and_alpha(path: Path):
    """Return (rgb uint8 HxWx3, alpha_stats, alpha_varying)."""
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

def choose_games():
    """4 per game: distinct (w,h) preferred, deterministic by sha1(file name)."""
    out = {}
    for g in ('game0', 'game1', 'game2', 'game3'):
        inv = INV['games'][g]
        pool = [x for x in (inv['shots'] or inv['top']) if 'error' not in x]
        pool.sort(key=lambda x: hkey(x['name']))
        chosen = []; seen = set()
        for x in pool:
            if len(chosen) >= 4: break
            k = (x['w'], x['h'])
            if k in seen: continue
            chosen.append(x); seen.add(k)
        for x in pool:
            if len(chosen) >= 4: break
            if x not in chosen: chosen.append(x)
        # prefer at most two RGBA samples per game without changing the count
        out[g] = chosen
    return out

def choose_photos():
    counts = {'p_root': 2, 'p_cny2010': 2, 'p_dali2013': 2, 'p_nat2014_c': 1, 'p_nat2014_f': 1,
              'p_cny2016': 2, 'p_yuquan2011': 1, 'p_class': 1, 'p_tonghai': 1, 'p_xilongtan': 1,
              'p_amp': 1, 'p_cats': 1}
    out = {}
    for g, n in counts.items():
        inv = INV['photos'][g]
        files = [x for x in inv['files'] if 'error' not in x]
        if not files: raise SystemExit('no files for ' + g)
        if g == 'p_root':
            pool = [x for x in files if x['mode'] in ('RGB', 'RGBA') and x['w'] >= x['h'] and x['w'] * x['h'] >= 1_500_000]
        else:
            maxpix = max(x['w'] * x['h'] for x in files)
            pool = [x for x in files if x['w'] * x['h'] >= 0.5 * maxpix]
        if len(pool) < n: pool = files
        pool.sort(key=lambda x: hkey(x['name']))
        chosen = []; dims = set()
        for x in pool:
            if len(chosen) >= n: break
            k = (x['w'], x['h'])
            if k in dims and len(pool) > n: continue
            chosen.append(x); dims.add(k)
        for x in pool:
            if len(chosen) >= n: break
            if x not in chosen: chosen.append(x)
        out[g] = chosen
    return counts, out

APP_CLASS = ROOTS['app_class']

PHOTO_GROUP_LABELS = {'p_root': 'photo_root', 'p_cny2010': 'photo_g2010', 'p_dali2013': 'photo_g2013',
                      'p_nat2014_c': 'photo_g2014a', 'p_nat2014_f': 'photo_g2014b', 'p_cny2016': 'photo_g2016',
                      'p_yuquan2011': 'photo_g2011', 'p_class': 'photo_gclass', 'p_tonghai': 'photo_gtonghai',
                      'p_xilongtan': 'photo_gxilongtan', 'p_amp': 'photo_gamp', 'p_cats': 'photo_gcats'}

def add_image_item(items, raw_dir: Path, rid: str, category: str, group: str, src_path: Path, src_kind: str,
                   layouts, extra=None):
    raw_dir.mkdir(parents=True, exist_ok=True)
    rgb, astat, alpha_varying = load_pixels_and_alpha(src_path)
    h, w = rgb.shape[:2]
    files = {}
    p_rgb = raw_dir / (rid + '_rgb24.raw')
    rgb.tofile(p_rgb); files['rgb24'] = raw_info(p_rgb)
    if 'i420' in layouts or 'nv12' in layouts:
        i420, nv12 = i420_from_rgb(rgb)
        if 'i420' in layouts:
            p = raw_dir / (rid + '_i420.raw'); p.write_bytes(i420); files['i420'] = raw_info(p)
        if 'nv12' in layouts:
            p = raw_dir / (rid + '_nv12.raw'); p.write_bytes(nv12); files['nv12'] = raw_info(p)
    assert files['rgb24']['bytes'] == w * h * 3
    item = {'id': rid, 'category': category, 'group': group, 'width': w, 'height': h, 'pixels': w * h,
            'has_alpha': bool(astat.get('has_alpha')), 'alpha_varying': bool(alpha_varying), 'alpha': astat,
            'source': {'kind': src_kind, 'path': str(src_path), 'bytes': src_path.stat().st_size, 'sha256': sha256_file(src_path)},
            'layouts': files}
    if extra: item.update(extra)
    items.append(item)
    print('[item]', rid, category, group, f'{w}x{h}', 'alpha_varying=' + str(alpha_varying), 'layouts=' + ','.join(files.keys()), flush=True)
    return item

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='', help='comma list: auto,windows,games,photos')
    ap.add_argument('--reuse-existing', action='store_true', help='skip an item if all its raw files exist and hashes already in manifest')
    a = ap.parse_args()
    only = set(x for x in a.only.split(',') if x) or {'auto', 'windows', 'games', 'photos'}
    RES.mkdir(parents=True, exist_ok=True)
    manifest_path = R6 / 'manifest.json'
    old = {}
    if manifest_path.exists() and a.reuse_existing:
        for it in json.loads(manifest_path.read_text(encoding='utf-8')).get('items', []):
            ok = all((R6 / f['path']).is_file() and (R6 / f['path']).stat().st_size == f['bytes'] for f in it.get('layouts', {}).values())
            if ok: old[it['id']] = it
    items = []
    t0 = time.time()
    # ---------------- auto: 70 decoded I420 frames + NV12 for f00/f05 of every camera ----------------
    if 'auto' in only:
        auto_map = {}
        probe = [l.split('\t') for l in (R6 / 'auto_probe.tsv').read_text(encoding='utf-8').splitlines() if l.strip()]
        probe_by_cam = {p[0]: p for p in probe}
        src_dir = ROOT / 'bin/2026-11-03-10-02-00_fovs_1s'
        for cam in sorted(probe_by_cam):
            _, name, ws, hs, ns, pf = probe_by_cam[cam]
            w, h, n = int(ws), int(hs), int(ns)
            auto_map[cam] = {'camera': name, 'source': str(src_dir / f'2026-11-03-10-02-00_fovs_{name}_vision_cc.h265'), 'width': w, 'height': h, 'frames': n, 'pix_fmt': pf}
            h265_sha = sha256_file(Path(auto_map[cam]['source']))
            nv_frames = {'f00', 'f05'}
            for fi in range(n):
                fid = f'{cam}_f{fi:02d}'
                p_i420 = RAW / 'auto' / (fid + '_i420.raw')
                if not p_i420.exists(): raise SystemExit('missing decoded frame ' + str(p_i420))
                if p_i420.stat().st_size != w * h * 3 // 2: raise SystemExit('bad i420 size ' + str(p_i420))
                layouts = {'i420': raw_info(p_i420)}
                if f'f{fi:02d}' in nv_frames:
                    p_nv = RAW / 'auto' / (fid + '_nv12.raw')
                    y = np.fromfile(p_i420, dtype=np.uint8, count=w * h)
                    uv = np.fromfile(p_i420, dtype=np.uint8, offset=w * h, count=2 * (w // 2) * (h // 2))
                    cw, ch = (w + 1) // 2, (h + 1) // 2
                    U = uv[:cw * ch].reshape(ch, cw); V = uv[cw * ch:].reshape(ch, cw)
                    pair = np.empty((ch, cw, 2), dtype=np.uint8); pair[..., 0] = U; pair[..., 1] = V
                    with open(p_nv, 'wb') as f:
                        f.write(y.tobytes()); f.write(pair.tobytes())
                    assert p_nv.stat().st_size == w * h * 3 // 2
                    layouts['nv12'] = raw_info(p_nv)
                items.append({'id': 'auto_' + fid, 'category': 'auto', 'group': f'auto_{w}x{h}', 'width': w, 'height': h,
                              'pixels': w * h, 'has_alpha': False, 'alpha_varying': False, 'alpha': None,
                              'source': {'kind': 'h265_stream', 'path': auto_map[cam]['source'], 'sha256': h265_sha,
                                         'camera': name, 'frame_index': fi, 'pix_fmt': pf, 'decoded_with': 'ffmpeg rawvideo yuvj420p' },
                              'layouts': layouts})
            print('[auto]', cam, name, f'{w}x{h}', n, 'frames', flush=True)
        # keep the camera map for stats; written below
    auto_map_doc = {}
    if (R6 / 'auto_probe.tsv').exists():
        for l in (R6 / 'auto_probe.tsv').read_text(encoding='utf-8').splitlines():
            if not l.strip(): continue
            cam, name, ws, hs, ns, pf = l.split('\t')
            auto_map_doc[cam] = {'camera': name, 'width': int(ws), 'height': int(hs), 'frames': int(ns), 'pix_fmt': pf,
                                 'source': str(ROOT / 'bin/2026-11-03-10-02-00_fovs_1s' / f'2026-11-03-10-02-00_fovs_{name}_vision_cc.h265')}
    # ---------------- windows: 16 CUA window screenshots ----------------
    if 'windows' in only:
        for x in INV['windows']:
            fn = Path(x['path']); rid = fn.name[:5]
            if not rid.startswith('win'): raise SystemExit('unexpected window file ' + fn.name)
            app = '_'.join(fn.stem.split('_')[1:-1])
            add_image_item(items, RAW / 'windows', rid, 'window', 'window_cua', fn, 'window_screenshot_png',
                           ['rgb24', 'i420'], {'app_class': APP_CLASS.get(app, 'other'), 'app_token': app})
    # ---------------- games: 16 screenshots, 4 per game, 3 layouts ----------------
    if 'games' in only:
        chosen = choose_games()
        gi = 0
        for g in ('game0', 'game1', 'game2', 'game3'):
            inv = INV['games'][g]
            base = Path(inv['sub']) if inv['sub'] else Path(inv['dir'])
            for x in chosen[g]:
                rid = f'game{gi:02d}'; gi += 1
                add_image_item(items, RAW / 'games', rid, 'game', g, base / x['name'], 'game_screenshot',
                               ['rgb24', 'i420', 'nv12'], {'game_label': g})
    # ---------------- photos: 16 from 12 groups (15 per named folder coverage) ----------------
    if 'photos' in only:
        counts, chosen = choose_photos()
        pi = 0
        for g, n in counts.items():
            src_dir = Path(INV['photos'][g]['dir'])
            for x in chosen[g]:
                rid = f'photo{pi:02d}'; pi += 1
                add_image_item(items, RAW / 'photos', rid, 'photo', PHOTO_GROUP_LABELS[g], src_dir / x['name'], 'photo_image',
                               ['rgb24', 'i420'], {'photo_label': g})
    # If filtering --only, keep old items for the other categories.
    if a.reuse_existing:
        have = set(it['id'] for it in items)
        items.extend(v for k, v in old.items() if k not in have)
    items.sort(key=lambda x: (['auto', 'window', 'game', 'photo'].index(x['category']), x['id']))

    # ---------------- stats ----------------
    def agg(sel):
        its = [it for it in items if sel(it)]
        return {'items': len(its), 'pixels': sum(it['pixels'] for it in its),
                'raw_bytes': {lay: sum(it['layouts'][lay]['bytes'] for it in its if lay in it['layouts']) for lay in ('rgb24', 'i420', 'nv12')},
                'layout_items': {lay: sum(1 for it in its if lay in it['layouts']) for lay in ('rgb24', 'i420', 'nv12')}}
    category_stats = {c: agg(lambda it, c=c: it['category'] == c) for c in ('auto', 'window', 'game', 'photo')}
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
                     'items_alpha_varying': sum(1 for it in items if it['alpha_varying']),
                     'by_category': {}}
    for it in items:
        if it['has_alpha']:
            c = alpha_summary['by_category'].setdefault(it['category'], {'with_alpha_channel': 0, 'alpha_varying': 0})
            c['with_alpha_channel'] += 1; c['alpha_varying'] += int(it['alpha_varying'])

    manifest = {'schema': 'qoi-next-realset-v1', 'generated_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
                'note': 'IGNORED local-only dataset manifest. Contains local source names/paths; do not copy into research reports.',
                'root': str(R6), 'raw_root': 'raw',
                'conversions': {'rgb24': CONV_RGB24, 'i420': CONV_I420, 'nv12': CONV_NV12},
                'counts': {'items': len(items), 'by_category': category_stats, 'by_group': group_stats, 'by_dimensions': dim_stats,
                           'total_pixels': sum(it['pixels'] for it in items),
                           'total_raw_bytes': sum(f['bytes'] for it in items for f in it['layouts'].values())},
                'alpha_summary': alpha_summary, 'alpha_items': alpha_items,
                'missing': {'benji_zhaopian': '本机照片: 未找到（OneDrive Pictures 下无同名目录；用户 Pictures 下仅有 Screenshots）',
                            'note': 'OneDrive Pictures 下存在 Camera Roll，但按用户说明只标注缺失的“本机照片”，未用其他目录冒充' },
                'auto_cameras': auto_map_doc, 'auto_discrepancy': '用户说明为7相机各10帧4K；实测仅cam00/cam01为3840x2160，cam02..cam06为1920x1536；7相机各10帧，ffprobe+解码字节数复核',
                'groups': {'game_labels': ROOTS['game_labels'],
                           'photo_labels': {v: INV['photos'][k]['dir'] for k, v in PHOTO_GROUP_LABELS.items()},
                           'window_classes': {x['path'][-30:]: APP_CLASS.get('_'.join(Path(x['path']).stem.split('_')[1:-1]), 'other') for x in INV['windows']}},
                'items': items}
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding='utf-8')
    # anonymous per-item CSV (no source paths / names)
    with open(RES / 'dataset_items.csv', 'w', newline='', encoding='utf-8') as f:
        wr = csv.writer(f)
        wr.writerow(['id', 'category', 'group', 'width', 'height', 'pixels', 'has_alpha', 'alpha_varying',
                     'rgb24_bytes', 'i420_bytes', 'nv12_bytes', 'rgb24_sha256', 'i420_sha256', 'nv12_sha256'])
        for it in items:
            l = it['layouts']
            wr.writerow([it['id'], it['category'], it['group'], it['width'], it['height'], it['pixels'], int(it['has_alpha']), int(it['alpha_varying']),
                         l.get('rgb24', {}).get('bytes', ''), l.get('i420', {}).get('bytes', ''), l.get('nv12', {}).get('bytes', ''),
                         l.get('rgb24', {}).get('sha256', ''), l.get('i420', {}).get('sha256', ''), l.get('nv12', {}).get('sha256', '')])
    stats = {'schema': 'qoi-next-realset-stats-v1', 'generated_utc': manifest['generated_utc'], 'items': len(items),
             'by_category': category_stats, 'by_group': group_stats, 'by_dimensions': dim_stats,
             'alpha_summary': alpha_summary, 'alpha_items': alpha_items, 'missing': manifest['missing'],
             'auto_discrepancy': manifest['auto_discrepancy'],
             'auto_cameras_anonymous': {k: {'width': v['width'], 'height': v['height'], 'frames': v['frames'], 'pix_fmt': v['pix_fmt']} for k, v in auto_map_doc.items()},
             'total_pixels': manifest['counts']['total_pixels'], 'total_raw_bytes': manifest['counts']['total_raw_bytes'],
             'conversions': manifest['conversions']}
    (RES / 'dataset_stats.json').write_text(json.dumps(stats, ensure_ascii=False, indent=1), encoding='utf-8')
    print('[done]', len(items), 'items in', round(time.time() - t0, 1), 's; manifest', manifest_path)
    print('[counts]', json.dumps(category_stats, ensure_ascii=False))
    print('[alpha]', json.dumps(alpha_summary, ensure_ascii=False))
    for g, v in group_stats.items(): print('  group', g, v['items'], 'items', v['pixels'], 'px', v['layouts'])
    print('[dims]', json.dumps({k: v['items'] for k, v in dim_stats.items()}, ensure_ascii=False))
    al = [it['id'] for it in items if it['alpha_varying']]
    print('[alpha_varying]', al)

if __name__ == '__main__':
    main()