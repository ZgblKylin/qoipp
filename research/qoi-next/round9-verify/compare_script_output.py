#!/usr/bin/env python3
# 将 review-rate8/i420.ps1 原脚本输出与 i420.csv、独立估算逐项对照。
import csv, json, os
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
def read(p):
    with open(p, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))
script = read(os.path.join(ROOT, 'bin', 'qoi-next-research', 'round9-verify', 'review8_script_output.csv'))
review = read(os.path.join(ROOT, 'bin', 'qoi-next-research', 'review-rate8', 'i420.csv'))
mine = {r['id']: r for r in read(os.path.join(HERE, 'estimate_review8.csv'))}
res = dict(script_rows=len(script), review_rows=len(review), ids_equal=([r['id'] for r in script]==[r['id'] for r in review]),
           script_vs_review_mismatches={}, script_vs_mine_mismatches={})
cols_common = ['id','width','height','qoy','base','tail','tailTag','tailTagRow','rowOnly','tailRow','rawTailBytes','tailCodeBits','sameRows','totalRows']
for col in cols_common:
    bad = [(s['id'], s[col], r[col]) for s, r in zip(script, review) if s[col] != r[col]]
    if bad: res['script_vs_review_mismatches'][col] = bad[:10]
mapbits = {'baseBits':'baseBits','tailBits':'tailBits','tailTagBits':'tailTagBits','tailTagRowBits':'tailTagRowBits','rowBits':'rowOnlyBits','tailRowBits':'tailRowBits'}
for scol, mcol in mapbits.items():
    bad = [(s['id'], s[scol], mine[s['id']][mcol]) for s in script if s[scol] != mine[s['id']][mcol]]
    if bad: res['script_vs_mine_mismatches'][scol] = bad[:10]
for col in cols_common:
    if col in ('id',): continue
    bad = [(r['id'], r[col], mine[r['id']][col]) for r in review if r[col] != mine[r['id']][col]]
    if bad: res.setdefault('review_vs_mine_after_script', {})[col] = bad[:10]
res['ok'] = not res['script_vs_review_mismatches'] and not res['script_vs_mine_mismatches'] and not res.get('review_vs_mine_after_script') and res['ids_equal']
with open(os.path.join(HERE, 'script_compare.json'), 'w', encoding='utf-8') as f: json.dump(res, f, ensure_ascii=False, indent=1)
print(json.dumps(res, ensure_ascii=False, indent=1))
