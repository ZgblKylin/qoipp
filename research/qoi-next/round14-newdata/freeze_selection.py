#!/usr/bin/env python3
"""Round14-newdata: freeze selection from screened candidates (run after visual review).

Reads semantic_review.json (explicit per-title decisions) and writes ignored frozen manifest
plus tracked anonymous selection/screening CSVs. Does not encode.
"""
from pathlib import Path
import csv, json, sys

sys.stdout.reconfigure(encoding='utf-8', errors='replace')
ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'bin/qoi-next-research/build-alpha14/newdata14'
RES = ROOT / 'research/qoi-next/round14-newdata/results'
RES.mkdir(parents=True, exist_ok=True)
CAPS = {'natural_cutout': 8, 'original_character_artwork': 4, 'texture_material': 4}
PRIORITY = ['natural_cutout', 'original_character_artwork', 'texture_material']


def main():
    screen = json.loads((OUT / 'screen_results.json').read_text(encoding='utf-8'))
    review = json.loads((OUT / 'semantic_review.json').read_text(encoding='utf-8'))
    qualified = []
    excluded = []
    for r in screen:
        rv = review.get(r['title'])
        if rv is None:
            raise SystemExit('missing semantic review for ' + r['title'])
        r['semantic_decision'] = rv.get('decision')
        r['semantic_reason'] = rv.get('reason')
        r['family'] = rv.get('family', 'commons_photo_cutout')
        r['form'] = rv.get('form', 'single')
        if rv.get('decision') == 'qualified' and r['alpha_gate'] and not r['source_sha_in_union_forbidden']:
            qualified.append(r)
        else:
            excluded.append(r)
    selected = []
    for cat in PRIORITY:
        pool = sorted([r for r in qualified if r['cls'] == cat and r['semantic_decision'] == 'qualified'], key=lambda r: r['source_sha256'])
        fams = set()
        for r in pool:
            if len([x for x in selected if x['cls'] == cat]) >= CAPS[cat]:
                r['selection_note'] = 'capped_by_prereg_cap'
                excluded.append(r)
                continue
            if r['family'] in fams:
                r['selection_note'] = 'same_family_duplicate'
                excluded.append(r)
                continue
            fams.add(r['family'])
            selected.append(r)
    for i, r in enumerate(selected):
        r['id'] = 'r14n%02d' % i
        r['selected'] = True
    for r in screen:
        r.setdefault('selected', False)
        r.setdefault('id', '')
    # ignored frozen manifest (contains source titles/paths/licenses)
    frozen = dict(schema='qoi-next-round14-newdata-selection-frozen-v1',
                  note='IGNORED; contains source titles/URLs/licenses/local paths. Frozen before any encoding.',
                  caps=CAPS, qualified_count=len(qualified), selected_count=len(selected),
                  selected=[{k: r[k] for k in ('id','cand','title','cls','family','form','path','width','height','pixels','source_sha256','license','artist','page','url','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct','hidden_transparent_pixels','hidden_nonzero_rgb_pixels','hidden_unique_rgb','hidden_rgb_sha256','png_colortype','has_trns')} for r in selected],
                  screened_excluded=[{k: r.get(k) for k in ('cand','title','cls','semantic_decision','semantic_reason','selection_note','alpha_gate','source_sha256','width','height','alpha_min','alpha_unique','alpha_partial_pct','png_colortype','has_trns')} for r in excluded if r['cand'] not in [x['cand'] for x in selected]])
    (OUT / 'selection_frozen.json').write_text(json.dumps(frozen, ensure_ascii=False, indent=1), encoding='utf-8')
    # tracked anonymous selection
    cols = ['id','category','family','form','width','height','pixels','source_mode','alpha_min','alpha_max','alpha_unique',
            'alpha_zero_pct','alpha_full_pct','alpha_partial_pct','source_bytes','source_sha256',
            'hidden_transparent_pixels','hidden_nonzero_rgb_pixels','hidden_unique_rgb','hidden_rgb_sha256','png_colortype','has_trns']
    with (RES / 'r14n_selection_anonymous.csv').open('w', encoding='utf-8', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=cols)
        wr.writeheader()
        for r in selected:
            wr.writerow(dict(id=r['id'], category=r['cls'], family=r['family'], form=r['form'], width=r['width'], height=r['height'],
                             pixels=r['pixels'], source_mode='RGBA', alpha_min=r['alpha_min'], alpha_max=r['alpha_max'], alpha_unique=r['alpha_unique'],
                             alpha_zero_pct=r['alpha_zero_pct'], alpha_full_pct=r['alpha_full_pct'], alpha_partial_pct=r['alpha_partial_pct'],
                             source_bytes=r['source_bytes'], source_sha256=r['source_sha256'], hidden_transparent_pixels=r['hidden_transparent_pixels'],
                             hidden_nonzero_rgb_pixels=r['hidden_nonzero_rgb_pixels'], hidden_unique_rgb=r['hidden_unique_rgb'], hidden_rgb_sha256=r['hidden_rgb_sha256'],
                             png_colortype=r['png_colortype'], has_trns=int(r['has_trns'])))
    # tracked anonymous screened/excluded table (no titles/paths)
    scols = ['cand','width','height','pixels','source_sha256','alpha_min','alpha_max','alpha_unique','alpha_zero_pct','alpha_full_pct','alpha_partial_pct',
             'png_colortype','has_trns','alpha_gate','source_sha_in_union_forbidden','semantic_decision','selection_note','selected_id']
    with (RES / 'r14n_screened_anonymous.csv').open('w', encoding='utf-8', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=scols)
        wr.writeheader()
        for r in sorted(screen, key=lambda r: r['cand']):
            wr.writerow(dict(cand=r['cand'], width=r['width'], height=r['height'], pixels=r['pixels'], source_sha256=r['source_sha256'],
                             alpha_min=r['alpha_min'], alpha_max=r['alpha_max'], alpha_unique=r['alpha_unique'], alpha_zero_pct=r['alpha_zero_pct'],
                             alpha_full_pct=r['alpha_full_pct'], alpha_partial_pct=r['alpha_partial_pct'], png_colortype=r['png_colortype'],
                             has_trns=int(r['has_trns']), alpha_gate=int(r['alpha_gate']), source_sha_in_union_forbidden=r['source_sha_in_union_forbidden'],
                             semantic_decision=r.get('semantic_decision'), selection_note=r.get('selection_note', 'selected' if r.get('selected') else r.get('semantic_reason', '')),
                             selected_id=r.get('id', '')))
    print('qualified', len(qualified), 'selected', len(selected), 'excluded', len(excluded))
    for r in selected:
        print('SELECT', r['id'], r['cls'], r['family'], r['width'], r['height'], r['source_sha256'][:16], r['alpha_unique'], r['alpha_partial_pct'])


if __name__ == '__main__':
    main()
