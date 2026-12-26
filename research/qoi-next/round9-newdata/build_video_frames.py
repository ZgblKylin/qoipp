#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Wrap the 14 new video frames (8 from a new screen recording 842x1050, 6 from a new 4K H.264 test video) as ignored round9 raw + anonymous stats.
Not auto footage, not static window screenshots; new video-frame source category for round9 data inventory."""
import csv, hashlib, json, os, sys, time
from datetime import datetime, timezone
from pathlib import Path
import numpy as np
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R9 = ROOT / 'bin/qoi-next-research/data/round9'
OUT = R9 / 'video'
RES = HERE / 'results'
SCREEN = Path(r'E:\Downloads\屏幕录制 2026-12-06 142843.mp4')
PEL = Path(r'E:\Downloads\pelican-test-4k.mp4')
SCREEN_T = [0.05, 0.45, 0.85, 1.25, 1.65, 2.05, 2.45, 2.85]
PEL_T = [1, 20, 45, 70, 100, 130]

def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for c in iter(lambda: f.read(1 << 20), b''): h.update(c)
    return h.hexdigest()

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

def main():
    t0 = time.time(); RES.mkdir(parents=True, exist_ok=True)
    # source video provenance (ignored manifest only)
    src = {'screen_recording': {'path': str(SCREEN), 'bytes': SCREEN.stat().st_size, 'sha256': sha(SCREEN)},
           'pelican_test_4k': {'path': str(PEL), 'bytes': PEL.stat().st_size, 'sha256': sha(PEL)}}
    # ensure source video paths/shas were not used by round6/7/8/corpus
    used_paths = set(); used_sha = set()
    for rd in ('round6', 'round7', 'round8'):
        m = json.loads((ROOT / 'bin/qoi-next-research/data' / rd / 'manifest.json').read_text(encoding='utf-8'))
        for it in m['items']:
            s = it.get('source', {})
            if s.get('path'): used_paths.add(str(Path(s['path']).resolve()).lower())
            if s.get('sha256'): used_sha.add(s['sha256'].lower())
    for r in csv.DictReader(open(ROOT / 'research/qoi-next/corpus/results/inventory.csv', encoding='utf-8')):
        if r.get('source'):
            try: used_paths.add(str(Path(r['source']).resolve()).lower())
            except OSError: pass
        if r.get('source_sha256'): used_sha.add(r['source_sha256'].lower())
    for k, v in src.items():
        assert str(Path(v['path']).resolve()).lower() not in used_paths, ('video path used', k)
        assert v['sha256'] not in used_sha, ('video sha used', k)
    specs = []
    for i, t in enumerate(SCREEN_T):
        specs.append({'id': 'r9v%02d' % i, 'group': 'new_screen_video_frame', 'source': 'screen_recording', 't': t,
                      'w': 842, 'h': 1050, 'note': 'new 3.23 s screen recording 842x1050 30fps H.264 (screen/window video content, not a static CUA window)'})
    for j, t in enumerate(PEL_T):
        specs.append({'id': 'r9v%02d' % (len(SCREEN_T) + j), 'group': 'new_4k_video_frame', 'source': 'pelican_test_4k', 't': t,
                      'w': 3840, 'h': 2160, 'note': 'new 143 s 3840x2160 60fps H.264 test video frame (not auto driving footage)'})
    items = []; seen = set()
    for sp in specs:
        rid = sp['id']; w = sp['w']; h = sp['h']; px = w * h
        p_rgb = OUT / (rid + '_rgb24.raw')
        raw = p_rgb.read_bytes()
        assert len(raw) == px * 3, (rid, len(raw), px * 3)
        hs = hashlib.sha256(raw).hexdigest()
        assert hs not in seen, ('duplicate frame content', rid)
        seen.add(hs)
        rgb = np.frombuffer(raw, dtype=np.uint8).reshape(h, w, 3)
        i420, nv12 = i420_from_rgb(rgb)
        p_i = OUT / (rid + '_i420.raw'); p_i.write_bytes(i420)
        p_n = OUT / (rid + '_nv12.raw'); p_n.write_bytes(nv12)
        files = {'rgb24': {'path': p_rgb.relative_to(R9).as_posix(), 'bytes': len(raw), 'sha256': hs},
                 'i420': {'path': p_i.relative_to(R9).as_posix(), 'bytes': len(i420), 'sha256': hashlib.sha256(i420).hexdigest()},
                 'nv12': {'path': p_n.relative_to(R9).as_posix(), 'bytes': len(nv12), 'sha256': hashlib.sha256(nv12).hexdigest()}}
        item = {'id': rid, 'category': 'video_frame', 'group': sp['group'], 'width': w, 'height': h, 'pixels': px,
                'source_video': sp['source'], 'timestamp_s': sp['t'], 'note': sp['note'], 'layouts': files}
        items.append(item)
        print('[video]', rid, sp['group'], '%dx%d' % (w, h), 't=', sp['t'], 'rgb_sha=', hs[:12], flush=True)
    now = datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    manifest = {'schema': 'qoi-next-round9-video-frames-v1', 'generated_utc': now,
                'note': 'IGNORED local manifest for new video frames; sources in E:\\Downloads; NOT auto driving footage and NOT new CUA screenshots.',
                'source_videos': src, 'extraction': 'ffmpeg -ss <t> -i <video> -frames:v 1 -pix_fmt rgb24 -f rawvideo (WSL ffmpeg); i420/nv12 prepared by the same BT.601 integer approximation as round6/7/8 from rgb24.',
                'overlap_check': {'source_video_paths_used_before': 0, 'source_video_shas_used_before': 0, 'duplicate_frame_content': 0},
                'items': items}
    (R9 / 'video_manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding='utf-8')
    with open(RES / 'video_items.csv', 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f)
        w.writerow(['id', 'category', 'group', 'width', 'height', 'pixels', 'source_kind', 'timestamp_s', 'rgb24_sha256', 'i420_sha256', 'nv12_sha256'])
        for it in items:
            w.writerow([it['id'], it['category'], it['group'], it['width'], it['height'], it['pixels'], it['source_video'], it['timestamp_s'],
                        it['layouts']['rgb24']['sha256'], it['layouts']['i420']['sha256'], it['layouts']['nv12']['sha256']])
    with open(R9 / 'video_streams.tsv', 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, delimiter='\t', lineterminator='\n')
        w.writerow(['id', 'category', 'group', 'layout', 'width', 'height', 'pixels', 'raw_path', 'bytes', 'sha256'])
        for it in items:
            for lay in ('rgb24', 'i420', 'nv12'):
                L = it['layouts'][lay]
                w.writerow([it['id'], it['category'], it['group'], lay, it['width'], it['height'], it['pixels'],
                            'bin/qoi-next-research/data/round9/' + L['path'], L['bytes'], L['sha256']])
    print('[done]', len(items), 'video frames in', round(time.time() - t0, 1), 's')

if __name__ == '__main__':
    main()
