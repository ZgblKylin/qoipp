#!/usr/bin/env python3
"""Paired-round ratios, bootstrap median CIs, and raw-sample outlier scan for perf13 final data."""
import csv, json, math, random, statistics
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf13'
RAW = P / 'results/raw_samples'
RES = P / 'results'

def pct(v, q):
    v = sorted(v)
    if len(v) == 1: return v[0]
    k = (len(v) - 1) * q / 100.0
    f = math.floor(k); c = math.ceil(k)
    return v[f] if f == c else v[f] + (v[c] - v[f]) * (k - f)

def boot_ci(vals, seed=1313, B=10000):
    rng = random.Random(seed); out = []
    n = len(vals)
    for _ in range(B):
        s = [vals[rng.randrange(n)] for _ in range(n)]
        out.append(pct(s, 50))
    return pct(out, 2.5), pct(out, 97.5)

groups = {}  # (run,label,op) -> {round: mbps}
all_rows = defaultdict(list)
for f in sorted(RAW.glob('*.csv')):
    rid = f.stem
    for r in csv.DictReader(open(f, encoding='utf-8')):
        k = (rid, r['label'], r['op']); rnd = int(r['round']); mb = float(r['mbps'])
        groups.setdefault(k, {})[rnd] = mb
        all_rows[k].append((rnd, mb, int(r['passes']), int(r['elapsed_ns']), int(r['order'])))

pairs = []
for fmt in ('rgb24','rgba32','i420','yuva420p'):
    for op in ('encode','decode'): pairs.append((f'q1_{fmt}', op, 'qn798', 'qn873', 'Q1 873/798'))
q2pairs = [('v11_formal','v11_noref','REF17 at 0x24'), ('v11_formal','v11_noindex2','INDEX2 policy net'),
           ('v11_noindex2','v11_notab2','tab2 maintenance only'), ('v11_formal','v11_notab2','tab2+INDEX2 total'),
           ('v10_rgba10','v10_noref','REF17 at 0x04'), ('v11_formal','v10_rgba10','0x24 vs 0x04 formal'),
           ('v11_notab2','v10_rgba10','same payload size 0x24 vs 0x04')]
for a,b,n in q2pairs: pairs.append(('q2_rgba_ablation','encode',a,b,n))
for a,b,n in [('v0d_noest','v0d_est','estimate-only cost'), ('v0d_noest','v15_formal','0x15 vs 0x0D noest'), ('v0d_est','v15_formal','emit+select net vs est-only')]:
    pairs.append(('q3_yuva_gap8','encode',a,b,n))
for fmt in ('i420','yuva420p'): pairs.append((f'q4_enc_{fmt}','encode','stream_staged','stream_replay','replay vs staged encode'))
for fmt in ('rgb24','rgba32','i420','yuva420p'): pairs.append((f'q4_dec_{fmt}','decode','stream_staged','stream_rowsink','RowSink vs WholeRaw'))
for fmt in ('rgb24','yuva420p'):
    for ch in ('stream_chunk64','stream_chunk4096','stream_chunk65536'): pairs.append((f'q4_chunk_{fmt}','decode','stream_staged',ch,ch+' vs whole'))
for a,b,n in [('qn798','earlycmp','earlycmp vs base'), ('qn798','copy799','copy799 vs base'), ('earlycmp','copy799','copy799 vs earlycmp')]: pairs.append(('q5_copy799','encode',a,b,n))

out = []; md = ['# 配对轮次对比与离群扫描', '', '|run|op|a|b|对比|轮数|速度比 b/a 中位|p10–p90|bootstrap median 95% CI|b 更快轮数/a 更快轮数/持平轮数|', '|---|---|---|---|---|---:|---:|---|---|---|']
for rid, op, a, b, name in pairs:
    ra = groups.get((rid,a,op)); rb = groups.get((rid,b,op))
    if not ra or not rb: print('missing', rid, op, a, b); continue
    common = sorted(set(ra) & set(rb))
    ratios = [rb[k]/ra[k] for k in common]
    ci_lo, ci_hi = boot_ci(ratios)
    med = pct(ratios, 50); p10 = pct(ratios, 10); p90 = pct(ratios, 90)
    faster = sum(1 for x in ratios if x > 1.0); slower = sum(1 for x in ratios if x < 1.0); tie = len(ratios)-faster-slower
    rec = {'run':rid,'op':op,'a':a,'b':b,'contrast':name,'rounds':len(common),'speed_ratio_b_over_a_median':med,
           'speed_ratio_p10':p10,'speed_ratio_p90':p90,'speed_ratio_min':min(ratios),'speed_ratio_max':max(ratios),
           'time_ratio_b_over_a_median':1.0/med,'bootstrap_median_ci95_lo':ci_lo,'bootstrap_median_ci95_hi':ci_hi,
           'b_faster_rounds':faster,'a_faster_rounds':slower,'tie_rounds':tie}
    out.append(rec)
    md.append(f"|{rid}|{op}|{a}|{b}|{name}|{len(common)}|{med:.4f}|{p10:.4f}–{p90:.4f}|{ci_lo:.4f}–{ci_hi:.4f}|{faster}/{slower}/{tie}|")
with open(RES / 'pairwise_contrasts.csv','w',encoding='utf-8',newline='') as f:
    w=csv.DictWriter(f,fieldnames=list(out[0])); w.writeheader(); w.writerows(out)

# outlier scan: flag samples outside 0.85x..1.15x of per-group median (report only tails)
md += ['', '## 原始样本离群扫描（超出该组中位 ±15%）', '', '|run|label|op|n|median MB/s|min|max|max/min|离群样本(round: MB/s)|', '|---|---|---|---:|---:|---:|---:|---:|---|']
out2 = []
for k, rows in sorted(groups.items()):
    rid, lab, op = k; vals = list(rows.values()); med = pct(vals, 50)
    outs = [f'{r}:{v:.1f}' for r, v in sorted(rows.items()) if v < 0.85*med or v > 1.15*med]
    rec={'run':rid,'label':lab,'op':op,'n':len(vals),'median_mbps':med,'min_mbps':min(vals),'max_mbps':max(vals),'max_over_min':max(vals)/min(vals),'outliers':';'.join(outs)}
    out2.append(rec)
    if outs or max(vals)/min(vals) > 1.35:
        md.append(f"|{rid}|{lab}|{op}|{len(vals)}|{med:.2f}|{min(vals):.2f}|{max(vals):.2f}|{max(vals)/min(vals):.3f}|{', '.join(outs)}|")
with open(RES / 'outlier_scan.csv','w',encoding='utf-8',newline='') as f:
    w=csv.DictWriter(f,fieldnames=list(out2[0])); w.writeheader(); w.writerows(out2)
md.append('')
with open(RES / 'pairwise_contrasts.md','w',encoding='utf-8') as f: f.write('\n'.join(md)+'\n')
# also print compact table
for r in out:
    print(f"{r['run']:20s} {r['op']:6s} {r['a']:13s}->{r['b']:13s} med={r['speed_ratio_b_over_a_median']:.4f} p10-90={r['speed_ratio_p10']:.3f}-{r['speed_ratio_p90']:.3f} CI95={r['bootstrap_median_ci95_lo']:.3f}-{r['bootstrap_median_ci95_hi']:.3f} b/a faster/slower={r['b_faster_rounds']}/{r['a_faster_rounds']} ({r['contrast']})")
print('flagged groups', sum(1 for x in out2 if x['outliers'] or x['max_over_min']>1.35))
