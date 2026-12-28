#!/usr/bin/env python3
"""Summarize actual round13 stream files: bytes, SHA, roundtrip, wins, grouped totals."""
from __future__ import annotations
import csv, hashlib, json
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
BUILD = ROOT / 'bin' / 'qoi-next-research' / 'build-round13-newdata'
RES = ROOT / 'research' / 'qoi-next' / 'round13-newdata' / 'results'

def sha(p): return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def rd(p): return Path(p).read_bytes()

manifest = json.loads((BUILD/'newdata_manifest.json').read_text(encoding='utf-8'))['items']
up = {}
with (BUILD/'upstream_raw.csv').open(encoding='utf-8-sig', newline='') as f:
    for r in csv.DictReader(f): up[(r['id'], r['layout'], r['upstream'])] = r

rows = []
for m in manifest:
    iid = m['id']; w=m['width']; h=m['height']; px=m['pixels']
    rawpaths = {k: str(ROOT/v['path']) for k,v in m['layouts'].items()}
    q = up[(iid,'rgba32','qoi')]; y = up[(iid,'yuva420p','qoy')]
    qstream = BUILD/'upstream_streams'/(iid+'_rgba32.qoi'); ystream = BUILD/'upstream_streams'/(iid+'_yuva420p.qoy')
    qbytes = qstream.stat().st_size; ybytes = ystream.stat().st_size
    assert qbytes == int(q['bytes']) and ybytes == int(y['bytes'])
    qrt = int(q['qoi_roundtrip']) == 1 and qbytes > 0; yrt = int(y['qoy_roundtrip']) == 1 and int(y['layout_roundtrip']) == 1
    assert qrt and yrt
    rdir = BUILD/'candidate/rgba11_0x24'; ydir = BUILD/'candidate/yuva11_0x15'
    rstream = rdir/'streams'/(iid+'.qnc'); ystream2 = ydir/'streams'/(iid+'.qnc')
    rdec = rdir/'decoded'/(iid+'.raw'); ydec = ydir/'decoded'/(iid+'.raw')
    rbytes = rstream.stat().st_size; ybytes2 = ystream2.stat().st_size
    rflags = rd(rstream)[4]; yflags = rd(ystream2)[4]
    rrt = rd(rdec) == rd(rawpaths['rgba32']); yrt2 = rd(ydec) == rd(rawpaths['yuva420p'])
    assert rrt and yrt2 and rflags == 0x24 and yflags == 0x15
    row = {'id': iid, 'category': m['category'], 'family': m['family'], 'form': m.get('form'), 'width': w, 'height': h, 'pixels': px, 'K_rgba': m['K_rgba'], 'K_rgb': m['K_rgb'],
           'qoi_bytes': qbytes, 'qoi_bpp': qbytes*8.0/px, 'qoi_roundtrip': 1 if qrt else 0, 'qoi_stream_sha256': sha(qstream),
           'qoy4_bytes': ybytes, 'qoy4_bpp': ybytes*8.0/px, 'qoy4_roundtrip': 1 if yrt else 0, 'qoy4_layout_roundtrip': 1 if yrt else 0, 'qoy4_stream_sha256': sha(ystream),
           'rgba11_0x24_bytes': rbytes, 'rgba11_0x24_bpp': rbytes*8.0/px, 'rgba11_0x24_delta_bytes_vs_qoi': rbytes-qbytes, 'rgba11_0x24_savings_pct': 100.0*(qbytes-rbytes)/qbytes,
           'rgba11_0x24_outcome': 'win' if rbytes<qbytes else ('tie' if rbytes==qbytes else 'loss'), 'rgba11_0x24_flags': int(rflags), 'rgba11_0x24_roundtrip': 1 if rrt else 0, 'rgba11_0x24_stream_sha256': sha(rstream),
           'yuva11_0x15_bytes': ybytes2, 'yuva11_0x15_bpp': ybytes2*8.0/px, 'yuva11_0x15_delta_bytes_vs_qoy4': ybytes2-ybytes, 'yuva11_0x15_savings_pct': 100.0*(ybytes-ybytes2)/ybytes,
           'yuva11_0x15_outcome': 'win' if ybytes2<ybytes else ('tie' if ybytes2==ybytes else 'loss'), 'yuva11_0x15_flags': int(yflags), 'yuva11_0x15_roundtrip': 1 if yrt2 else 0, 'yuva11_0x15_stream_sha256': sha(ystream2)}
    rows.append(row)

cols = list(rows[0].keys())
with (RES/'r13_candidates_actual.csv').open('w', encoding='utf-8', newline='') as f:
    wr=csv.DictWriter(f, fieldnames=cols); wr.writeheader()
    for r in rows:
        rr = dict(r)
        for k,v in list(rr.items()):
            if isinstance(v,float): rr[k]=f'{v:.6f}'
        wr.writerow(rr)

def agg(rs):
    n=len(rs); px=sum(r['pixels'] for r in rs)
    q=sum(r['qoi_bytes'] for r in rs); y=sum(r['qoy4_bytes'] for r in rs); r=sum(r['rgba11_0x24_bytes'] for r in rs); u=sum(r['yuva11_0x15_bytes'] for r in rs)
    def outc(k):
        o=[r[k] for r in rs]; return {'win':o.count('win'),'tie':o.count('tie'),'loss':o.count('loss')}
    return {'items': n, 'pixels': px, 'qoi_bytes': q, 'rgba11_0x24_bytes': r, 'rgba_delta_bytes': r-q, 'rgba_savings_pct': 100.0*(q-r)/q if q else None, 'rgba_outcomes': outc('rgba11_0x24_outcome'), 'qoy4_bytes': y, 'yuva11_0x15_bytes': u, 'yuva_delta_bytes': u-y, 'yuva_savings_pct': 100.0*(y-u)/y if y else None, 'yuva_outcomes': outc('yuva11_0x15_outcome')}

by_cat = {k: agg([r for r in rows if r['category']==k]) for k in sorted(set(r['category'] for r in rows))}
by_fam = {k: agg([r for r in rows if r['family']==k]) for k in sorted(set(r['family'] for r in rows))}
total = agg(rows)
with (RES/'r13_groups.csv').open('w', encoding='utf-8', newline='') as f:
    fields=['group_type','group','items','pixels','qoi_bytes','rgba11_0x24_bytes','rgba_delta_bytes','rgba_savings_pct','rgba_win','rgba_tie','rgba_loss','qoy4_bytes','yuva11_0x15_bytes','yuva_delta_bytes','yuva_savings_pct','yuva_win','yuva_tie','yuva_loss']
    wr=csv.DictWriter(f, fieldnames=fields); wr.writeheader()
    for gt, groups in [('category',by_cat),('family',by_fam)]:
        for g,a in groups.items():
            row={'group_type':gt,'group':g,**{k:a[k] for k in ['items','pixels','qoi_bytes','rgba11_0x24_bytes','rgba_delta_bytes','rgba_savings_pct','qoy4_bytes','yuva11_0x15_bytes','yuva_delta_bytes','yuva_savings_pct']},'rgba_win':a['rgba_outcomes']['win'],'rgba_tie':a['rgba_outcomes']['tie'],'rgba_loss':a['rgba_outcomes']['loss'],'yuva_win':a['yuva_outcomes']['win'],'yuva_tie':a['yuva_outcomes']['tie'],'yuva_loss':a['yuva_outcomes']['loss']}
            wr.writerow(row)
    a=total; wr.writerow({'group_type':'overall','group':'all',**{k:a[k] for k in ['items','pixels','qoi_bytes','rgba11_0x24_bytes','rgba_delta_bytes','rgba_savings_pct','qoy4_bytes','yuva11_0x15_bytes','yuva_delta_bytes','yuva_savings_pct']},'rgba_win':a['rgba_outcomes']['win'],'rgba_tie':a['rgba_outcomes']['tie'],'rgba_loss':a['rgba_outcomes']['loss'],'yuva_win':a['yuva_outcomes']['win'],'yuva_tie':a['yuva_outcomes']['tie'],'yuva_loss':a['yuva_outcomes']['loss']})

tools = {}
for name, p in {'c99ref12_qoi_next_h':'research/qoi-next/c99ref12/qoi_next.h','c99ref12_qnref_c':'research/qoi-next/c99ref12/qnref.c','qnref_binary':'bin/qoi-next-research/build-round13-newdata/bin/qnref','alpha_baseline_binary':'bin/qoi-next-research/build-round13-newdata/build/alpha_baseline','upstream_qoi_h':'third_party/qoi.h','upstream_qoi_ref':'benchmark/qoi_ref.cpp','upstream_qoy_ref':'benchmark/qoy_ref.c','upstream_qoypp_bench_image':'benchmark/qoypp_bench_image.cpp','upstream_baseline_alpha':'research/qoi-next/round9-newdata/baseline_alpha.cpp'}.items():
    fp=ROOT/p; tools[name]={'sha256': sha(fp), 'bytes': fp.stat().st_size}
tools['note'] = 'RGBA11 0x24 and YUVA11 0x15 encoded/decoded with read-only c99ref12 C99 reference qoi_next.h (798 counted lines, SHA d8d2a977...) + qnref.c CLI, compiled gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror. Upstream QOI RGBA32/QOY4 from round9-newdata/baseline_alpha.cpp compiled g++ -O2 -std=c++14 with benchmark/qoi_ref.cpp, qoy_ref.c, qoypp_bench_image.cpp. No source modified.'
(RES/'tool_freeze.json').write_text(json.dumps(tools, indent=1), encoding='utf-8')

summary = {'schema':'qoi-next-round13-newdata-results-v1', 'note':'Single software-bundled original character illustration sheet (multi-pose character_sheet/sprite sheet, NOT a single full-body illustration) from Qt example resources; lead round13 decision: include as 1 new original_character_artwork item with form=character_sheet; single standalone full-body character illustration remains 0. Not random, not a new blind holdout for population inference; no natural person/scene cutout or general transparent material found. Actual complete-stream bytes only; no estimates, no speed claims.', 'artwork_form': 'character_sheet', 'single_full_body_character_illustration_selected': 0, 'items': rows, 'by_category': by_cat, 'by_family': by_fam, 'overall': total, 'all_roundtrips': all(r['qoi_roundtrip'] and r['qoy4_roundtrip'] and r['qoy4_layout_roundtrip'] and r['rgba11_0x24_roundtrip'] and r['yuva11_0x15_roundtrip'] for r in rows), 'flags_all_expected': all(r['rgba11_0x24_flags']==0x24 and r['yuva11_0x15_flags']==0x15 for r in rows), 'tools': tools}
(RES/'r13_results_summary.json').write_text(json.dumps(summary, indent=1, ensure_ascii=False), encoding='utf-8')
print(json.dumps({'overall': total, 'by_category': by_cat, 'by_family': by_fam, 'all_roundtrips': summary['all_roundtrips'], 'flags_all_expected': summary['flags_all_expected']}, indent=1))
print('--- per item')
for r in rows:
    print(r['id'], r['category'], 'QOI', r['qoi_bytes'], 'RGBA11', r['rgba11_0x24_bytes'], 'delta', r['rgba11_0x24_delta_bytes_vs_qoi'], f"{r['rgba11_0x24_savings_pct']:.4f}%", r['rgba11_0x24_outcome'], '| QOY4', r['qoy4_bytes'], 'YUVA11', r['yuva11_0x15_bytes'], 'delta', r['yuva11_0x15_delta_bytes_vs_qoy4'], f"{r['yuva11_0x15_savings_pct']:.4f}%", r['yuva11_0x15_outcome'])
