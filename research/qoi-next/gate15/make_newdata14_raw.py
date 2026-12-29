#!/usr/bin/env python3
"""Regenerate newdata14 RGBA/YUVA raw deterministically from ignored source PNGs.

Run with Windows Python (Pillow+numpy):  py -3 research/qoi-next/gate15/make_newdata14_raw.py
Writes only into ignored bin/qoi-next-research/build-gate15/raw/newdata14 and verifies
bytes/SHA against research/qoi-next/round14-newdata/results/r14n_items.csv.
"""
import csv, hashlib, sys
from pathlib import Path
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
BUILD = ROOT / 'bin/qoi-next-research/build-gate15'
OUT = BUILD / 'raw' / 'newdata14'

def sha(b):
    return hashlib.sha256(b).hexdigest()

def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()

def i420_from_rgb(rgb):
    R = rgb[..., 0].astype(np.int32); G = rgb[..., 1].astype(np.int32); B = rgb[..., 2].astype(np.int32)
    Y = (((66 * R + 129 * G + 25 * B + 128) >> 8) + 16).clip(0, 255).astype(np.uint8)
    U = (((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128).clip(0, 255).astype(np.uint8)
    V = (((112 * R - 94 * G - 18 * B + 128) >> 8) + 128).clip(0, 255).astype(np.uint8)
    h, w = rgb.shape[:2]; cw, ch = (w + 1) // 2, (h + 1) // 2
    if w & 1:
        U = np.pad(U, ((0, 0), (0, 1)), mode='edge'); V = np.pad(V, ((0, 0), (0, 1)), mode='edge')
    if h & 1:
        U = np.pad(U, ((0, 1), (0, 0)), mode='edge'); V = np.pad(V, ((0, 1), (0, 0)), mode='edge')
    Uc = ((U.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2).astype(np.uint8)
    Vc = ((V.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2).astype(np.uint8)
    return Y.tobytes() + Uc.tobytes() + Vc.tobytes()

def main():
    items = list(csv.DictReader(open(ROOT / 'research/qoi-next/round14-newdata/results/r14n_items.csv', encoding='utf-8')))
    commons = ROOT / 'bin/qoi-next-research/build-alpha14/newdata/commons'
    ok = 0
    for it in items:
        iid = it['id']; w = int(it['width']); h = int(it['height'])
        src = commons / (it['source_sha256'][:16] + '.png')
        if not src.exists():
            print('MISSING source png', src); return 2
        if sha_file(src) != it['source_sha256']:
            print('source sha mismatch', iid); return 2
        im = Image.open(src)
        if im.size != (w, h): print('size mismatch', iid); return 2
        rgba = np.asarray(im.convert('RGBA'), dtype=np.uint8).copy()
        rgb = rgba[..., :3].copy(); alpha = rgba[..., 3].copy()
        i420 = i420_from_rgb(rgb); yuva = i420 + alpha.tobytes()
        d = OUT / iid; d.mkdir(parents=True, exist_ok=True)
        for name, data, bkey, skey in [('rgba32', rgba.tobytes(), 'rgba32_bytes', 'rgba32_sha256'), ('yuva420p', yuva, 'yuva420p_bytes', 'yuva420p_sha256')]:
            if len(data) != int(it[bkey]): print('size mismatch', iid, name, len(data), it[bkey]); return 2
            if sha(data) != it[skey]: print('sha mismatch', iid, name); return 2
            fp = d / (name + '.raw')
            if not fp.exists() or sha_file(fp) != it[skey]:
                fp.write_bytes(data)
            if sha_file(fp) != it[skey]: print('written sha mismatch', iid, name); return 2
        ok += 1
        print(iid, 'rgba32', it['rgba32_bytes'], 'yuva420p', it['yuva420p_bytes'], 'OK')
    print('newdata14 raw ready:', ok, 'items at', OUT)
    return 0

if __name__ == '__main__':
    sys.exit(main())
