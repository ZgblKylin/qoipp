#!/usr/bin/env python3
"""Round13 alpha inventory: read-only header scan + threaded Pillow verification.
Writes only ignored bin/qoi-next-research/build-round13-newdata/. No codec runs here."""
from __future__ import annotations
import argparse, csv, hashlib, json, os, re, subprocess, sys, time
from collections import Counter, defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round13-newdata'
SPECS = BUILD / 'inventory_specs.json'
EXCL = BUILD / 'exclusions.json'
EXT = ('.png', '.jpg', '.jpeg', '.tif', '.tiff', '.webp', '.tga', '.dds', '.bmp', '.gif')

def norm_path(p): return os.path.normcase(os.path.normpath(p))
def norm_parent(p): return os.path.normcase(os.path.dirname(os.path.normpath(p)))

def list_files_rg(paths):
    cmd = ['rg', '--files', '--no-ignore', '--hidden', '--threads', '4']
    for e in EXT:
        cmd += ['-g', '*' + e, '-g', '*' + e.upper()]
    cmd += list(paths)
    try:
        p = subprocess.run(cmd, capture_output=True, timeout=600)
        out = p.stdout.decode('utf-8', errors='replace')
        if out.strip():
            return [line for line in out.splitlines() if line.strip()]
        if p.returncode in (0, 1):
            return []
    except Exception as e:
        print('rg failed', paths, repr(e), file=sys.stderr)
    res = []
    for base in paths:
        for dp, dn, fn in os.walk(base):
            for f in fn:
                if os.path.splitext(f)[1].lower() in EXT:
                    res.append(os.path.join(dp, f))
    return res

def list_files_git(repos):
    res = []
    for repo in repos:
        try:
            p = subprocess.run(['git', '-C', repo, 'ls-files', '-z'], capture_output=True, timeout=120)
            for rel in p.stdout.decode('utf-8', errors='replace').split('\0'):
                if rel and os.path.splitext(rel)[1].lower() in EXT:
                    fp = os.path.join(repo, rel.replace('/', os.sep))
                    if os.path.isfile(fp): res.append(fp)
        except Exception as e:
            print('git ls-files failed', repo, repr(e), file=sys.stderr)
    return res

def png_alpha_info(path, size):
    try:
        with open(path, 'rb') as f:
            sig = f.read(8)
            if sig != b'\x89PNG\r\n\x1a\n':
                return (False, None, None, None, None, None, size)
            length = int.from_bytes(f.read(4), 'big'); typ = f.read(4)
            if typ != b'IHDR':
                return (False, None, None, None, None, None, size)
            ihdr = f.read(length)
            w = int.from_bytes(ihdr[0:4], 'big'); h = int.from_bytes(ihdr[4:8], 'big')
            bd = ihdr[8]; ct = ihdr[9]
            f.seek(8)
            has_trns = False
            for _ in range(500):
                lb = f.read(4)
                if len(lb) < 4: break
                ln = int.from_bytes(lb, 'big'); ty = f.read(4)
                if ty == b'tRNS': has_trns = True
                if ty == b'IDAT' or ty == b'IEND': break
                f.seek(ln + 4, 1)
            return (True, ct, has_trns, bd, w, h, size)
    except Exception:
        return (False, None, None, None, None, None, size)

def check_one(r):
    p = r['path']; pool = r['pool']
    try:
        with open(p, 'rb') as f: raw = f.read()
        sha = hashlib.sha256(raw).hexdigest(); nb = len(raw)
        if nb > 25_000_000:
            return pool, 'over_source_byte_limit', None
        im = Image.open(p)
        if im.format != 'PNG':
            return pool, 'not_png_pillow', None
        w, h = im.size
        px = w * h
        rgba = im.convert('RGBA')
        hist = rgba.getchannel('A').histogram()
        amin = min(k for k, v in enumerate(hist) if v)
        amax = max(k for k, v in enumerate(hist) if v)
        auniq = sum(1 for v in hist if v)
        if not (amin < 255 and auniq > 1):
            return pool, 'png_alpha_constant', None
        size_ok = bool(16 <= w <= 8192 and 16 <= h <= 8192 and 4096 <= px <= 16777216 and nb <= 25000000)
        if not size_ok:
            return pool, 'alpha_varying_size_rejected', None
        nz = hist[0]; nf = hist[255]; np_ = px - nz - nf
        data = rgba.tobytes()
        rec = {'pool': pool, 'path': p, 'source_sha256': sha, 'bytes': nb, 'w': w, 'h': h, 'pixels': px,
               'source_mode': im.mode, 'alpha_min': amin, 'alpha_max': amax, 'alpha_unique': auniq,
               'alpha_zero_pct': round(100.0*nz/px, 4), 'alpha_full_pct': round(100.0*nf/px, 4),
               'alpha_partial_pct': round(100.0*np_/px, 4),
               'rgba_sha256': hashlib.sha256(data).hexdigest()}
        return pool, 'alpha_varying_size_ok', rec
    except Exception as e:
        return pool, 'error', None

def load_filters():
    ex = json.loads(EXCL.read_text(encoding='utf-8'))
    old_paths = set(ex['source_paths']); old_parents = set(ex['source_parents'])
    forbid = set(ex['union_forbidden_shas'])
    rx = [re.compile(x, re.I) for x in ex.get('family_path_regexes', [])]
    # category-level path excludes (commercial game data / AI painting templates) recorded separately
    extra_rx = [re.compile(r'[\\/]wc3files[\\/]', re.I)]
    return old_paths, old_parents, forbid, rx, extra_rx

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--stage', choices=['headers', 'full'], default='headers')
    args = ap.parse_args()
    hdr_out = BUILD / 'inventory_headers.json'
    paths_out = BUILD / 'alpha_capable_paths.jsonl'
    cand_out = BUILD / 'inventory_candidates.json'
    if args.stage == 'headers':
        old_paths, old_parents, forbid, fam_rx, extra_rx = load_filters()
        per_pool = {}; all_alpha = []; header_records = []
        skipped_old = Counter(); skipped_size = Counter(); skipped_extra = Counter()
        for spec in json.loads(SPECS.read_text(encoding='utf-8'))['roots']:
            pool = spec['pool']; t0 = time.time()
            if 'tracked_repos' in spec:
                listed = list_files_git(spec['tracked_repos'])
            else:
                files = list(spec.get('paths', [])) + list(spec.get('files', []))
                listed = list_files_rg(files) if spec.get('paths') else [p for p in spec.get('files', []) if os.path.exists(p)]
            listed = sorted(set(listed))
            extc = Counter(os.path.splitext(p)[1].lower() for p in listed)
            pngs = [p for p in listed if p.lower().endswith('.png')]
            # stat sizes once
            sizes = {}
            for p in pngs:
                try: sizes[p] = os.path.getsize(p)
                except OSError: sizes[p] = 0
            with ThreadPoolExecutor(max_workers=24) as ex:
                infos = list(ex.map(lambda p: png_alpha_info(p, sizes[p]), pngs))
            alpha_cap = []; png_ok = 0; bad = 0; const_info = Counter()
            for p, info in zip(pngs, infos):
                if not info[0]:
                    bad += 1; continue
                png_ok += 1
                _, ct, trns, bd, w, h, sz = info
                if ct in (4, 6) or trns:
                    np_ = norm_path(p); par = norm_parent(p)
                    if np_ in old_paths or par in old_parents or any(rx.search(p) for rx in fam_rx):
                        skipped_old[pool] += 1; continue
                    if any(rx.search(p) for rx in extra_rx):
                        skipped_extra[pool] += 1; continue
                    px = w*h
                    if not (16 <= w <= 8192 and 16 <= h <= 8192 and 4096 <= px <= 16777216 and sz <= 25000000):
                        skipped_size[pool] += 1; continue
                    alpha_cap.append(p)
                    header_records.append({'pool': pool, 'path': p, 'color_type': ct, 'tRNS': trns, 'bit_depth': bd, 'w': w, 'h': h, 'bytes': sz})
                else:
                    const_info[str(ct)] += 1
            per_pool[pool] = {'listed_images': len(listed), 'by_ext': dict(extc), 'png_files': len(pngs), 'png_valid_signature': png_ok, 'png_bad_signature': bad,
                              'alpha_capable_png': len(alpha_cap), 'header_old_family_excluded': skipped_old[pool], 'header_category_excluded': skipped_extra[pool],
                              'header_size_rejected': skipped_size[pool], 'header_passed': len(alpha_cap), 'png_opaque_color_types': dict(const_info), 'seconds': round(time.time()-t0, 2)}
            all_alpha.extend(alpha_cap)
            print(pool, per_pool[pool], flush=True)
        with paths_out.open('w', encoding='utf-8') as f:
            for r in header_records: f.write(json.dumps(r, ensure_ascii=False) + '\n')
        hdr_out.write_text(json.dumps({'schema': 'qoi-next-round13-inventory-headers-v1', 'per_pool': per_pool, 'alpha_capable_total': len(all_alpha)}, indent=1), encoding='utf-8')
        print('alpha_capable_total_after_filters', len(all_alpha))
    else:
        recs = [json.loads(l) for l in paths_out.read_text(encoding='utf-8').splitlines() if l.strip()]
        out = []; stats = defaultdict(Counter); t0 = time.time()
        with ThreadPoolExecutor(max_workers=12) as ex:
            for i, (pool, status, rec) in enumerate(ex.map(check_one, recs)):
                stats[pool][status] += 1
                if rec is not None: out.append(rec)
                if (i+1) % 5000 == 0: print('done', i+1, 'of', len(recs), round(time.time()-t0,1), flush=True)
        cand_out.write_text(json.dumps({'schema': 'qoi-next-round13-inventory-candidates-v1', 'stats': {k: dict(v) for k, v in stats.items()}, 'candidates': out}, ensure_ascii=False, indent=1), encoding='utf-8')
        print('TOTAL alpha-vary size_ok', len(out), 'seconds', round(time.time()-t0,1), flush=True)
        print(json.dumps({k: dict(v) for k, v in stats.items()}, indent=1), flush=True)

if __name__ == '__main__':
    main()
