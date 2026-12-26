#!/usr/bin/env python3
"""Inventory candidate images for round-6 realset. Output stays under ignored bin/.

The local source-root mapping is intentionally NOT stored here: it lives in the ignored
bin/qoi-next-research/data/round6/source_roots.json (anonymous keys game0.. / p_* only).
"""
import argparse, json
from pathlib import Path
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
R6 = ROOT / 'bin/qoi-next-research/data/round6'
EXTS = {'.png', '.jpg', '.jpeg', '.webp', '.bmp', '.jfif'}

def info(p: Path):
    try:
        with Image.open(p) as im:
            return {'name': p.name, 'size': p.stat().st_size, 'w': im.width, 'h': im.height, 'mode': im.mode}
    except Exception as e:
        return {'name': p.name, 'error': str(e)}

def files(d: Path):
    if not d.exists(): return []
    return sorted([p for p in d.iterdir() if p.is_file() and p.suffix.lower() in EXTS], key=lambda p: p.name)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--roots', default=str(R6 / 'source_roots.json'))
    ap.add_argument('--out', default=str(R6 / 'source_inventory.json'))
    a = ap.parse_args()
    roots = json.loads(Path(a.roots).read_text(encoding='utf-8'))
    inv = {'note': 'Ignored source inventory; contains local file names/paths. Do not copy into research reports.', 'games': {}, 'photos': {}, 'windows': []}
    for g, dstr in roots['games'].items():
        d = Path(dstr)
        sub = None
        for cand in ('ScreenShot', 'ScreenShots', 'screenshots', 'Screenshots'):
            if (d / cand).is_dir(): sub = d / cand; break
        inv['games'][g] = {'dir': str(d), 'sub': str(sub) if sub else None,
                           'top': [info(p) for p in files(d)],
                           'shots': [info(p) for p in files(sub)] if sub else []}
    for g, dstr in roots['photos'].items():
        d = Path(dstr)
        fs = files(d)
        inv['photos'][g] = {'dir': str(d), 'count': len(fs), 'files': [info(p) for p in fs]}
    wd = Path(roots['windows_dir'])
    inv['windows'] = [dict(info(p), path=str(p)) for p in sorted(wd.glob('win*.png'))]
    out = Path(a.out)
    out.write_text(json.dumps(inv, ensure_ascii=False, indent=1), encoding='utf-8')
    print('wrote', out)
    for g, v in inv['games'].items():
        print(g, 'shots', len(v['shots']), 'top', len(v['top']), sorted(set(x['mode'] for x in v['shots'] if 'mode' in x)))
    for g, v in inv['photos'].items():
        print(g, 'count', v['count'], 'modes', sorted(set(x['mode'] for x in v['files'] if 'mode' in x)))
    print('windows', len(inv['windows']))

if __name__ == '__main__':
    main()
