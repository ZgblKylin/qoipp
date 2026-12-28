#!/usr/bin/env python3
"""Round14-newdata: alpha/hidden-RGB screening of the downloaded Commons candidates + contact sheet.

Light-to-moderate CPU; run only outside the perf14 silent window. Writes ignored files only.
"""
from pathlib import Path
import csv, hashlib, json, struct, sys
import numpy as np
from PIL import Image, ImageDraw

sys.stdout.reconfigure(encoding='utf-8', errors='replace')
ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / 'bin/qoi-next-research/build-alpha14/newdata'
OUT = ROOT / 'bin/qoi-next-research/build-alpha14/newdata14'
OUT.mkdir(parents=True, exist_ok=True)
EX = json.loads((ROOT / 'bin/qoi-next-research/build-alpha14/newdata_exclusions.json').read_text(encoding='utf-8'))
FORBIDDEN = set(EX['union_forbidden_shas'])


def sha_file(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def main():
    dl = json.loads((SRC / 'commons_downloads.json').read_text(encoding='utf-8'))
    rows = []
    thumbs = []
    for title, rec in dl.items():
        if not rec.get('ok'):
            continue
        p = ROOT / rec['local']
        src_sha = sha_file(p)
        assert src_sha == rec['source_sha256'], (title, src_sha)
        b = p.read_bytes()
        w_ihdr, h_ihdr, depth, ct = struct.unpack('>IIBB', b[16:26])
        has_trns = b'tRNS' in b[:4096]
        im = Image.open(p)
        assert im.format == 'PNG' and im.size == (rec['w'], rec['h'])
        rgba = np.asarray(im.convert('RGBA'), dtype=np.uint8).copy()
        h, w = rgba.shape[:2]; px = w * h
        a = rgba[..., 3]
        hist = np.bincount(a.ravel(), minlength=256)
        amin = int(np.nonzero(hist)[0][0]); amax = int(np.nonzero(hist)[0][-1])
        auniq = int((hist > 0).sum())
        zero_px = int(hist[0]); full_px = int(hist[255]); part_px = px - zero_px - full_px
        hidden = rgba[a == 0][:, :3]
        hidden_nz = int((hidden != 0).any(axis=1).sum()) if len(hidden) else 0
        hidden_unique = int(len(np.unique(hidden.reshape(-1, 3), axis=0))) if len(hidden) else 0
        hidden_sha = hashlib.sha256(hidden.tobytes()).hexdigest()
        rec2 = dict(title=title, cls=rec['cls'], path=rec['local'], source_sha256=src_sha,
                    width=w, height=h, pixels=px, source_bytes=len(b), png_bytes=rec['bytes'],
                    png_colortype=ct, png_bitdepth=depth, has_trns=has_trns,
                    alpha_min=amin, alpha_max=amax, alpha_unique=auniq,
                    alpha_zero_px=zero_px, alpha_full_px=full_px, alpha_partial_px=part_px,
                    alpha_zero_pct=round(100.0 * zero_px / px, 4),
                    alpha_full_pct=round(100.0 * full_px / px, 4),
                    alpha_partial_pct=round(100.0 * part_px / px, 4),
                    hidden_transparent_pixels=int(len(hidden)), hidden_nonzero_rgb_pixels=hidden_nz,
                    hidden_unique_rgb=hidden_unique, hidden_rgb_sha256=hidden_sha,
                    source_sha_in_union_forbidden=int(src_sha in FORBIDDEN),
                    alpha_gate=bool(amin < 255 and auniq > 1),
                    license=rec.get('license'), artist=rec.get('artist'), page=rec.get('page'), url=rec.get('url'))
        rows.append(rec2)
        thumbs.append((p, rec2))
        print('SCREEN', title, w, h, 'ct', ct, 'trns', has_trns, 'amin', amin, 'auniq', auniq, 'partial%', rec2['alpha_partial_pct'], 'hidden_nz', hidden_nz, flush=True)
    # deterministic anonymous candidate order by source SHA
    rows.sort(key=lambda r: r['source_sha256'])
    for i, r in enumerate(rows):
        r['cand'] = 'cand%02d' % i
    by_path = {r['path']: r for r in rows}
    # contact sheet on checkerboard, 3 columns
    cell = 360; cols = 3; label_h = 34
    nrows = (len(rows) + cols - 1) // cols
    sheet = Image.new('RGB', (cols * cell, nrows * (cell + label_h)), (30, 30, 30))
    dr = ImageDraw.Draw(sheet)
    for idx, (p, r) in enumerate(sorted([(th[0], by_path[th[1]['path']]) for th in thumbs], key=lambda x: x[1]['cand'])):
        im = Image.open(p).convert('RGBA')
        im.thumbnail((cell - 8, cell - 8), Image.LANCZOS)
        bg = Image.new('RGB', (cell, cell), (120, 120, 120))
        bd = ImageDraw.Draw(bg)
        for yy in range(0, cell, 20):
            for xx in range(0, cell, 20):
                if ((xx // 20) + (yy // 20)) & 1:
                    bd.rectangle([xx, yy, xx + 19, yy + 19], fill=(200, 200, 200))
        ox = (cell - im.width) // 2; oy = (cell - im.height) // 2
        bg.paste(im, (ox, oy), im)
        cx = (idx % cols) * cell; cy = (idx // cols) * (cell + label_h)
        sheet.paste(bg, (cx, cy))
        lab = '%s %dx%d a0=%.1f%% ap=%.1f%% a=%d' % (r['cand'], r['width'], r['height'], r['alpha_zero_pct'], r['alpha_partial_pct'], r['alpha_unique'])
        dr.text((cx + 4, cy + cell + 8), lab, fill=(240, 240, 240))
    sheet.save(OUT / 'candidates_contact_sheet.png')
    (OUT / 'screen_results.json').write_text(json.dumps(rows, ensure_ascii=False, indent=1), encoding='utf-8')
    print('screened', len(rows), '->', OUT / 'screen_results.json')


if __name__ == '__main__':
    main()
