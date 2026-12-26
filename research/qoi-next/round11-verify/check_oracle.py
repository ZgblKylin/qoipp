#!/usr/bin/env python3
# Compare verify11 oracle output with review-rate10/rate.csv, column bycolumn.
import csv, json, os, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
def load(p):
    with open(p, newline='') as f: return list(csv.DictReader(f))
def main():
    oracle_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'bin/qoi-next-research/round11-verify/oracle11.csv')
    ref_path = os.path.join(ROOT, 'bin/qoi-next-research/review-rate10/rate.csv')
    oracle = load(oracle_path); ref = load(ref_path)
    assert len(oracle) == 119 and len(ref) == 119, (len(oracle), len(ref))
    cols = list(ref[0].keys())
    report = {'items': 119, 'columns': {}, 'all_mismatch_rows': []}
    assert [r['item'] for r in oracle] == [r['item'] for r in ref], 'order differs'
    for c in cols:
        mism = []
        for o, r in zip(oracle, ref):
            if o.get(c) != r.get(c): mism.append({'item': r['item'], 'ref': r.get(c), 'oracle': o.get(c)})
        total_ref = sum(int(r[c]) for r in ref) if c not in ('item','group') else None
        total_oracle = sum(int(o[c]) for o in oracle) if c not in ('item','group') else None
        report['columns'][c] = {'mismatches': len(mism), 'details': mism[:8], 'ref_total': total_ref, 'oracle_total': total_oracle}
        for m in mism: report['all_mismatch_rows'].append({'column': c, **m})
    # win/loss summaries of the estimate columns against rate.csv reference targets
    def wl(a, b):
        w=t=l=0
        for o in oracle:
            x=int(o[a]); y=int(o[b]);
            if x<y: w+=1
            elif x==y: t+=1
            else: l+=1
        return {'win':w,'tie':t,'loss':l}
    pairs = {
      'rgba_vs_qoi4': ('rgba','qoi4'), 'cache64_vs_qoi4': ('cache64','qoi4'),
      'cache256_vs_qoi4': ('cache256','qoi4'), 'cache1024_vs_qoi4': ('cache1024','qoi4'),
      'rehash64_vs_qoi4': ('rehash64','qoi4'), 'cache256linear_vs_qoi4': ('cache256linear','qoi4'),
      'cache256_no17_vs_qoi4': ('cache256_no17','qoi4'),
      'cache64_vs_rgba': ('cache64','rgba'), 'cache256_vs_rgba': ('cache256','rgba'),
      'cache1024_vs_rgba': ('cache1024','rgba'), 'rehash64_vs_rgba': ('rehash64','rgba'),
      'cache256linear_vs_rgba': ('cache256linear','rgba'), 'cache256_no17_vs_rgba': ('cache256_no17','rgba'),
      'A_gap8_vs_qoy4': ('A_gap8','qoy4'), 'all_gap8_vs_qoy4': ('all_gap8','qoy4'),
      'all_packed_vs_qoy4': ('all_packed','qoy4'), 'all_hybrid_vs_qoy4': ('all_hybrid','qoy4'),
      'yuva_vs_qoy4': ('yuva','qoy4'), 'A_gap8_vs_yuva': ('A_gap8','yuva'),
      'all_gap8_vs_yuva': ('all_gap8','yuva'), 'all_packed_vs_yuva': ('all_packed','yuva'), 'all_hybrid_vs_yuva': ('all_hybrid','yuva'),
      'all_gap8_vs_all_packed': ('all_gap8','all_packed'), 'all_gap8_vs_all_hybrid': ('all_gap8','all_hybrid'),
    }
    for name,(a,b) in pairs.items(): report.setdefault('win_tie_loss',{})[name]=wl(a,b)
    outjson = os.path.join(ROOT, 'research/qoi-next/round11-verify/oracle_check.json')
    with open(outjson,'w') as f: json.dump(report,f,ensure_ascii=False,indent=1)
    print('=== oracle vs rate.csv: columns with mismatches ===')
    ok=True
    for c in cols:
        d=report['columns'][c]
        if d['mismatches']:
            ok=False; print(f"{c}: {d['mismatches']} mismatches, e.g. {d['details'][:3]}")
    if ok: print('ALL 27 COLUMNS, 119 ROWS: 0 mismatches')
    print('=== totals (ref / oracle) ===')
    for c in cols:
        if c in ('item','group'): continue
        d=report['columns'][c]
        if d['ref_total']!=d['oracle_total']: print('TOTAL DIFF',c,d['ref_total'],d['oracle_total'])
    for c in ('qoy4','qoy3','qoyAbytes','yuva','qoi4','rgba','cache64','cache256','cache1024','rehash64','cache256linear','cache256_no17','A_gap8','all_gap8','all_packed','all_hybrid'):
        print(c, report['columns'][c]['ref_total'])
    print('=== win/tie/loss (oracle values, presumed same as ref if 0 mismatches) ===')
    for k,v in report['win_tie_loss'].items(): print(k,v)
    print('json:',outjson)
if __name__ == '__main__': main()