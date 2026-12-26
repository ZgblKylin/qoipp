#!/usr/bin/env python3
# -*- coding: utf-8 -*-
import csv, json
from pathlib import Path
from datetime import datetime, timezone
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
RES = HERE / 'results'
rows = list(csv.DictReader(open(RES / 'video_upstream_baseline.csv', encoding='utf-8')))
items = list(csv.DictReader(open(RES / 'video_items.csv', encoding='utf-8')))
gy = {it['id']: it['source_kind'] for it in items}
def agg(rs):
    px = sum(int(r['pixels']) for r in rs); b = sum(int(r['bytes']) for r in rs)
    return {'streams': len(rs), 'items': len(set(r['id'] for r in rs)), 'pixels': px, 'bytes': b, 'bpp': round(8.0 * b / px, 6) if px else None}
out = {'schema': 'qoi-next-round9-video-frame-upstream-v1', 'generated_utc': datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
       'rows': len(rows), 'items': len(items), 'roundtrip_verified_log': '[done] 42 streams verified' in (ROOT / 'bin/qoi-next-research/data/round9/video_baseline.log').read_text(encoding='utf-8', errors='replace'),
       'by_layout': {}, 'by_group_layout': []}
for lay in ('rgb24', 'i420', 'nv12'):
    out['by_layout'][lay] = agg([r for r in rows if r['layout'] == lay])
for g in ('new_screen_video_frame', 'new_4k_video_frame'):
    for lay in ('rgb24', 'i420', 'nv12'):
        rs = [r for r in rows if r['group'] == g and r['layout'] == lay]
        rec = {'group': g, 'layout': lay}; rec.update(agg(rs)); out['by_group_layout'].append(rec)
(RES / 'video_summary.json').write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding='utf-8')
print(json.dumps(out, ensure_ascii=False, indent=1))
