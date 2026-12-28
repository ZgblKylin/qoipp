#!/usr/bin/env python3
# Early independent byte-savings audit from perf14 verify_items.csv (before analyze.py).
import csv, json, os
from pathlib import Path
ROOT = Path('E:/Git/qoipp/.agents/worktrees/feat-qoi-next') if os.name == 'nt' else Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
RES = ROOT / 'research/qoi-next/perf14/results'
V = ROOT / 'research/qoi-next/round14-verify/results'
def rows(p, d=','):
    with open(p, encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f, delimiter=d))
vitems = rows(RES / 'verify_items.csv')
by = {}
for r in vitems: by.setdefault(r['set'], {}).setdefault(r['item'], {})[r['label']] = (int(r['stream_bytes']), r['stream_sha256'])
main = {}
for layout, fn in [('rgb','rgb_main.tsv'),('rgba','rgba_main.tsv'),('i420','i420_main.tsv'),('yuva','yuva_main.tsv')]:
    main[layout] = {r['id'] for r in rows(ROOT / 'research/qoi-next/perf13/manifests' / fn, '\t')}
def view(name, s, layout, subset=None):
    d = by.get(s, {}); ids = set(d) & (subset if subset is not None else set(d))
    out = {'view': name, 'layout': layout, 'items': len(ids)}
    def total(label):
        vals = [d[i].get(label) for i in ids]
        return None if any(v is None for v in vals) else sum(v[0] for v in vals)
    b798 = total('qn798'); bcopy = total('qn_copy799_orig'); bmerged = total('qn_merged'); bbase = total('qn_base'); bnog = total('qn_nogap')
    if b798 is not None and bcopy is not None:
        out['copy799_vs_798'] = {'baseline': b798, 'variant': bcopy, 'delta': b798 - bcopy, 'saved_pct': 100.0 * (b798 - bcopy) / b798 if b798 else 0.0}
    if b798 is not None and bmerged is not None:
        out['merged_vs_798'] = {'baseline': b798, 'variant': bmerged, 'delta': b798 - bmerged, 'saved_pct': 100.0 * (b798 - bmerged) / b798 if b798 else 0.0}
    if bnog is not None and bbase is not None:
        out['gap8_vs_nogap'] = {'baseline': bnog, 'variant': bbase, 'delta': bnog - bbase, 'saved_pct': 100.0 * (bnog - bbase) / bnog if bnog else 0.0, 'note': 'saved relative to nogap baseline (>=0 for yuva)'}
    return out
d148 = by['rgba_full148']; full144 = set(d148) - set(by.get('new4_rgba', {}))
views = [
  view('rgba_full148', 'rgba_full148', 'rgba'),
  view('rgba_full144', 'rgba_full148', 'rgba', full144),
  view('rgba_main7', 'rgba_full148', 'rgba', set(d148) & main['rgba']),
  view('yuva_full119', 'yuva_full119', 'yuva'),
  view('yuva_main7', 'yuva_full119', 'yuva', set(by['yuva_full119']) & main['yuva']),
  view('i420_full320', 'i420_full320', 'i420'),
  view('i420_main8', 'i420_full320', 'i420', set(by['i420_full320']) & main['i420']),
  view('rgb_full59', 'rgb_full59', 'rgb'),
  view('rgb_main7', 'rgb_full59', 'rgb', set(by['rgb_full59']) & main['rgb']),
]
for s in ['new4_rgba','new4_i420','new4_yuva','bear_rgba','bear_i420','bear_yuva']:
    views.append(view(s, s, 'yuva' if s.endswith('yuva') else ('rgba' if s.endswith('rgba') else 'i420')))
# verification_summary nogap_delta_pct denominator check
vs = json.loads((RES / 'verification_summary.json').read_text(encoding='utf-8'))
denom = []
for g, gd in vs['groups'].items():
    if 'nogap_delta_pct' in gd and gd.get('base_bytes'):
        correct = 100.0 * (gd['nogap_bytes'] - gd['base_bytes']) / gd['nogap_bytes'] if gd['nogap_bytes'] else 0.0
        denom.append({'set': g, 'summary_nogap_delta_pct': gd['nogap_delta_pct'], 'correct_relative_to_nogap_pct': correct, 'denominator_used_by_summary': 'base_bytes', 'delta_bytes': gd['nogap_delta_bytes'], 'base_bytes': gd['base_bytes'], 'nogap_bytes': gd['nogap_bytes']})
out = {'views': views, 'verification_summary_nogap_pct_audit': denom}
(V / 'perf14_verify_bytes_preaudit.json').write_text(json.dumps(out, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
for v in views:
    print(v['view'], v['items'], {k: {kk: (round(vv, 6) if isinstance(vv, float) else vv) for kk, vv in x.items() if kk != 'note'} for k, x in v.items() if isinstance(x, dict)})
print('nogap pct audit', json.dumps(denom, indent=2))