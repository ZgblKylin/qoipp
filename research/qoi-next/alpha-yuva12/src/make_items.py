#!/usr/bin/env python3
# Build the 14-item manifest for alpha-yuva12 (tracked metadata + ignored raw only).
import csv, hashlib, json, os, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
SRC = os.path.join(ROOT, 'research', 'qoi-next', 'alpha-yuva12')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-alpha-yuva12')
LEGACY13 = ['real_icon_ignore','real_icon_ribbon','real_icon_family','syn_icon_antialiased',
            'r10a31','r10a33','r10a37','r10a41','r10a42','r10a44','r10a52','r10a54','r10u07']
ALL = LEGACY13 + ['r11a12']
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
def main():
    os.makedirs(BUILD, exist_ok=True); os.makedirs(os.path.join(SRC, 'results'), exist_ok=True)
    old = {r['id']: r for r in csv.DictReader(open(os.path.join(ROOT, 'research/qoi-next/alpha9/items_alpha9.tsv'), encoding='utf-8', newline=''), delimiter='\t')}
    r10 = {r['id']: r for r in csv.DictReader(open(os.path.join(ROOT, 'research/qoi-next/round10-newdata/results/newdata_items.csv'), encoding='utf-8', newline=''))}
    r11 = {r['id']: r for r in csv.DictReader(open(os.path.join(ROOT, 'research/qoi-next/round11-newdata/results/r11_items.csv'), encoding='utf-8', newline=''))}
    rows = []; meta = []
    for i, item in enumerate(ALL):
        if item in old:
            r = old[item]; w = int(r['width']); h = int(r['height']); group = r['set']
            rgba = r['rgba32']; yuva = r['yuva420p']
            k = None; alpha_unique_ref = int(r['alpha_unique']); item_source = 'alpha9/items_alpha9.tsv'
        elif item in r10:
            r = r10[item]; w = int(r['width']); h = int(r['height']); group = 'round10:' + r['group']
            rgba = 'bin/qoi-next-research/build-round10-newdata/raw/%s/rgba32.raw' % item
            yuva = 'bin/qoi-next-research/build-round10-newdata/raw/%s/yuva420p.raw' % item
            k = None; alpha_unique_ref = int(r['alpha_unique']); item_source = 'round10-newdata/results/newdata_items.csv'
        elif item in r11:
            r = r11[item]; w = int(r['width']); h = int(r['height']); group = 'round11:' + r['bucket'] + ':' + r['source_type']
            rgba = 'bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw' % item
            yuva = 'bin/qoi-next-research/build-round11-newdata/raw/%s/yuva420p.raw' % item
            k = int(r['K_rgba']); alpha_unique_ref = int(r['alpha_unique']); item_source = 'round11-newdata/results/r11_items.csv'
        else:
            raise SystemExit('missing metadata for ' + item)
        rawr = os.path.join(ROOT, rgba); rawy = os.path.join(ROOT, yuva)
        assert os.path.exists(rawr), rawr
        assert os.path.exists(rawy), rawy
        cw = (w + 1) // 2; ch = (h + 1) // 2; wh = w * h; cc = cw * ch
        assert os.path.getsize(rawr) == 4 * wh, (item, os.path.getsize(rawr), 4 * wh)
        assert os.path.getsize(rawy) == 2 * wh + 2 * cc, (item, os.path.getsize(rawy), 2 * wh + 2 * cc)
        yraw = open(rawy, 'rb').read()
        a = yraw[wh + 2 * cc:]
        hist = [0] * 256
        for v in a: hist[v] += 1
        uniq = sum(1 for c in hist if c)
        assert uniq == alpha_unique_ref, (item, uniq, alpha_unique_ref)
        vals = [(v, c) for v, c in enumerate(hist) if c]
        zeros = hist[0]; full = hist[255]; partial = wh - zeros - full
        rows.append([item, group, w, h, rgba, yuva])
        meta.append(dict(order=i, item=item, group=group, width=w, height=h, pixels=wh,
                         rgba_path=rgba, yuva_path=yuva, rgba_sha256=sha(rawr), yuva_sha256=sha(rawy),
                         alpha_unique=uniq, alpha_zero=zeros, alpha_full=full, alpha_partial=partial,
                         alpha_zero_pct=round(100.0 * zeros / wh, 4), alpha_full_pct=round(100.0 * full / wh, 4),
                         alpha_partial_pct=round(100.0 * partial / wh, 4),
                         alpha_values=';'.join('%d:%d' % (v, c) for v, c in vals[:8]) + (';...' if len(vals) > 8 else ''),
                         binary_alpha=int(uniq <= 2), K_rgba=(k if k is not None else ''),
                         alpha_unique_meta=1, meta_source=item_source))
    with open(os.path.join(BUILD, 'items14.tsv'), 'w', encoding='utf-8', newline='') as f:
        f.write('id\tgroup\twidth\theight\trgba\tyuva\n')
        for r in rows: f.write('\t'.join(map(str, r)) + '\n')
    with open(os.path.join(SRC, 'results', 'items14_meta.csv'), 'w', encoding='utf-8', newline='') as f:
        wtr = csv.DictWriter(f, fieldnames=list(meta[0].keys())); wtr.writeheader(); wtr.writerows(meta)
    with open(os.path.join(SRC, 'results', 'items14_raw_sha256.csv'), 'w', encoding='utf-8', newline='') as f:
        wtr = csv.writer(f); wtr.writerow(['id', 'rgba_sha256', 'yuva_sha256'])
        for m in meta: wtr.writerow([m['item'], m['rgba_sha256'], m['yuva_sha256']])
    print('items', len(rows), '->', os.path.join(BUILD, 'items14.tsv'))
    for m in meta:
        print(m['item'], m['group'], m['width'], m['height'], 'alpha_unique', m['alpha_unique'], 'zero%', m['alpha_zero_pct'], 'values', m['alpha_values'])
if __name__ == '__main__': main()
