#!/usr/bin/env python3
"""Bounded local new-root probe for round14-newdata (tracked PNGs only).

Root paths come from the ignored local_newroot_specs.json manifest; tracked code contains
no machine paths. Details go to ignored newdata14/local_newroot_inventory.json.
"""
from pathlib import Path
import hashlib, json, subprocess, sys
from PIL import Image
import numpy as np

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'bin/qoi-next-research/build-alpha14/newdata14'
OUT.mkdir(parents=True, exist_ok=True)
SPECS = json.loads((OUT / 'local_newroot_specs.json').read_text(encoding='utf-8'))
REPOS = SPECS['repos']
WMP = Path(SPECS['wmp'])


def sha(b): return hashlib.sha256(b).hexdigest()


def check(path, meta):
    try:
        b = path.read_bytes()
    except Exception as e:
        return {'error': repr(e)}
    rec = dict(bytes=len(b), source_sha256=sha(b))
    if len(b) > 25000000 or not b.startswith(b'\x89PNG\r\n\x1a\n'):
        rec['excluded'] = 'size_or_signature'
        return rec
    try:
        im = Image.open(path)
        if im.format != 'PNG':
            rec['excluded'] = 'not_png'
            return rec
        arr = np.asarray(im.convert('RGBA'), dtype=np.uint8)
    except Exception as e:
        rec['excluded'] = 'decode_error:' + repr(e)
        return rec
    h, w = arr.shape[:2]
    rec.update(w=w, h=h, alpha_min=int(arr[..., 3].min()), alpha_unique=int(np.unique(arr[..., 3]).size))
    if not (16 <= w <= 8192 and 16 <= h <= 8192 and 4096 <= w * h <= 16777216):
        rec['excluded'] = 'size'
    elif not (rec['alpha_min'] < 255 and rec['alpha_unique'] > 1):
        rec['excluded'] = 'alpha_constant'
    else:
        rec['excluded'] = 'semantic_none: UI/icon resources only'
    return rec


def main():
    out = {'schema': 'qoi-next-round14-local-newroot-v1', 'repos': [], 'wmp': [], 'counts': {}}
    for rp in REPOS:
        p = Path(rp)
        info = {'root': rp, 'exists': p.exists(), 'tracked_png': 0, 'files': []}
        if p.exists():
            try:
                origin = subprocess.run(['git', '-C', str(p), 'remote', 'get-url', 'origin'], capture_output=True, text=True, timeout=15).stdout.strip()
                info['origin'] = origin
                if 'github.com' in origin:
                    ls = subprocess.run(['git', '-C', str(p), 'ls-files', '*.png', '*.PNG'], capture_output=True, text=True, timeout=30).stdout.splitlines()
                    info['tracked_png'] = len(ls)
                    for rel in ls[:100]:
                        info['files'].append(check(p / rel, info))
                else:
                    info['excluded'] = 'not_public_github'
            except Exception as e:
                info['error'] = repr(e)
        out['repos'].append(info)
    if WMP.exists():
        files = sorted(w for w in WMP.rglob('*.png') if w.is_file())
        out['wmp_count'] = len(files)
        for f in files[:50]:
            rec = check(f, out)
            rec['rel'] = str(f.relative_to(WMP)).replace('\\', '/')
            out['wmp'].append(rec)
    out['counts'] = {
        'repos_scanned': sum(1 for r in out['repos'] if r.get('origin', '').find('github.com') >= 0),
        'tracked_png_total': sum(r['tracked_png'] for r in out['repos']),
        'wmp_png_total': out.get('wmp_count', 0),
        'alpha_varying_size_ok': sum(1 for r in out['wmp'] if 'w' in r and not r.get('excluded', '').startswith(('size', 'alpha_constant', 'decode'))),
        'qualified_semantic': 0,
    }
    (OUT / 'local_newroot_inventory.json').write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
    print(json.dumps({k: v for k, v in out.items() if k not in ('wmp', 'repos')}, indent=1))


if __name__ == '__main__':
    main()
