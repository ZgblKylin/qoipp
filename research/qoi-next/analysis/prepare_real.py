from pathlib import Path
from PIL import Image
import numpy as np, hashlib, json
root = Path(r'E:\Git\qoipp\.agents\worktrees\feat-qoi-next\bin\qoi-next-research\data\real')
root.mkdir(parents=True, exist_ok=True)
sources = [
    ('win_img0', r'C:\Windows\Web\Wallpaper\Windows\img0.jpg'),
    ('win_img28', r'C:\Windows\Web\Wallpaper\ThemeC\img28.jpg'),
    ('win_img50', r'C:\Windows\Web\Wallpaper\Spotlight\img50.jpg'),
]
manifest = []
for name, src in sources:
    im = Image.open(src).convert('RGB')
    arr = np.asarray(im, dtype=np.uint8)
    h, w = arr.shape[:2]
    rgb_path = root / (name + '_rgb24.raw')
    arr.tofile(rgb_path)
    R = arr[:, :, 0].astype(np.int32); G = arr[:, :, 1].astype(np.int32); B = arr[:, :, 2].astype(np.int32)
    Y = (((66 * R + 129 * G + 25 * B + 128) >> 8) + 16).clip(0, 255).astype(np.uint8)
    U = (((-38 * R - 74 * G + 112 * B + 128) >> 8) + 128).clip(0, 255).astype(np.uint8)
    V = (((112 * R - 94 * G - 18 * B + 128) >> 8) + 128).clip(0, 255).astype(np.uint8)
    ph = h & 1; pw = w & 1
    if ph or pw:
        U = np.pad(U, ((0, ph), (0, pw)), mode='edge'); V = np.pad(V, ((0, ph), (0, pw)), mode='edge')
    cw, ch = (w + 1) // 2, (h + 1) // 2
    Uc = ((U.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2).astype(np.uint8)
    Vc = ((V.reshape(ch, 2, cw, 2).astype(np.int32).sum(axis=(1, 3)) + 2) >> 2).astype(np.uint8)
    i420 = root / (name + '_i420.raw')
    with open(i420, 'wb') as f:
        f.write(Y.tobytes()); f.write(Uc.tobytes()); f.write(Vc.tobytes())
    uv = np.empty((cw * ch, 2), dtype=np.uint8); uv[:, 0] = Uc.ravel(); uv[:, 1] = Vc.ravel()
    nv12 = root / (name + '_nv12.raw')
    with open(nv12, 'wb') as f:
        f.write(Y.tobytes()); f.write(uv.tobytes())
    manifest.append({'name': name, 'source': src, 'width': w, 'height': h, 'cw': cw, 'ch': ch, 'source_sha256': hashlib.sha256(Path(src).read_bytes()).hexdigest(), 'rgb24_sha256': hashlib.sha256(rgb_path.read_bytes()).hexdigest(), 'i420_sha256': hashlib.sha256(i420.read_bytes()).hexdigest(), 'nv12_sha256': hashlib.sha256(nv12.read_bytes()).hexdigest()})
    print(name, w, h, cw, ch, rgb_path.stat().st_size, i420.stat().st_size)
(root / 'manifest.json').write_text(json.dumps({'note': 'diagnostic external data decoded from local Windows wallpapers; RGB24 raw and BT.601 limited-range 4:2:0 conversions are dataset preparation only, not codec behavior', 'items': manifest}, ensure_ascii=False, indent=2), encoding='utf-8')