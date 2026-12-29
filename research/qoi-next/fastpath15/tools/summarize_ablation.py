#!/usr/bin/env python3
"""Summarize fastpath15 screening driver runs + meta JSON into paired tables (screening only)."""
import csv, json, statistics as st, random
from pathlib import Path
ROOT = Path(__file__).resolve().parents[4]
B = ROOT / 'bin/qoi-next-research/build-fastpath15'
OUT = ROOT / 'research/qoi-next/fastpath15/results'
OUT.mkdir(parents=True, exist_ok=True)
SEED = 20261229
def bootstrap_ci(vals, n=2000, seed=SEED):
    if len(vals) == 1: return (vals[0], vals[0])
    rng = random.Random(seed); meds = []
    for _ in range(n):
        s = [rng.choice(vals) for _ in vals]
        meds.append(st.median(s))
    meds.sort(); lo = meds[int(0.025 * (n - 1))]; hi = meds[int(0.975 * (n - 1))]
    return (lo, hi)
summary_rows = []; pair_rows = []; runs = {}
for meta_path in sorted(B.glob('meta_*.json')):
    meta = json.loads(meta_path.read_text())
    tag = meta['tag']; out_csv = ROOT / meta['out_csv']
    if not out_csv.exists(): continue
    rows = list(csv.DictReader(out_csv.open()))
    runs[tag] = {'meta': meta, 'rows': len(rows)}
    sets = meta.get('set', '')
    by = {}
    for r in rows:
        by.setdefault((r['label'], r['op']), []).append(r)
    for (label, op), rs in sorted(by.items()):
        rs = sorted(rs, key=lambda r: int(r['round']))
        mbps = [float(r['mbps']) for r in rs]
        ib = [int(r['instructions']) / int(r['total_bytes']) for r in rs if int(r['hw_ok'])]
        cb = [int(r['cycles']) / int(r['total_bytes']) for r in rs if int(r['hw_ok'])]
        summary_rows.append({'run': tag, 'set': sets, 'op': op, 'label': label, 'rounds': len(rs),
            'median_mbps': st.median(mbps), 'min_mbps': min(mbps), 'max_mbps': max(mbps),
            'median_instr_per_B': st.median(ib) if ib else '', 'median_cycles_per_B': st.median(cb) if cb else '',
            'passes_total': sum(int(r['passes']) for r in rs), 'target_ms': rs[0]['target_ms'], 'warmup_ms': rs[0]['warmup_ms'],
            'hw_ok': sum(int(r['hw_ok']) for r in rs), 'cpu_set': ','.join(sorted(set(r['cpu'] for r in rs))),
            'seed': rs[0]['seed'], 'mode': rs[0]['mode'], 'format': rs[0]['format']})
    labels = sorted(set(r['label'] for r in rows))
    ops = sorted(set(r['op'] for r in rows))
    for op in ops:
        table = {}
        for label in labels:
            rs = sorted([r for r in rows if r['label'] == label and r['op'] == op], key=lambda r: int(r['round']))
            if rs: table[label] = rs
        def paired(a, b):
            ra = {int(r['round']): float(r['mbps']) for r in table[a]}
            rb = {int(r['round']): float(r['mbps']) for r in table[b]}
            rounds = sorted(set(ra) & set(rb))
            return [ra[k] / rb[k] for k in rounds]
        pairs = []
        if 'pruned' in labels:
            for lab in labels:
                if lab != 'pruned': pairs.append((lab, 'pruned'))
        if 'qoy' in labels:
            for lab in labels:
                if lab not in ('qoy',) and lab != 'pruned': pairs.append((lab, 'qoy'))
        if 'qoi' in labels:
            for lab in labels:
                if lab != 'qoi' and lab != 'pruned': pairs.append((lab, 'qoi'))
        seen = set()
        for a, b in pairs:
            if (a, b) in seen or a not in table or b not in table: continue
            seen.add((a, b))
            ratios = paired(a, b); med = st.median(ratios); lo, hi = bootstrap_ci(ratios)
            def med_mbps(label): return st.median([float(r['mbps']) for r in table[label]])
            def ib(label):
                v = [int(r['instructions']) / int(r['total_bytes']) for r in table[label] if int(r['hw_ok'])]
                return st.median(v) if v else ''
            pair_rows.append({'run': tag, 'set': sets, 'op': op, 'A': a, 'B': b, 'rounds': len(ratios),
                'ratio_median': med, 'ci_low': lo, 'ci_high': hi,
                'a_faster_rounds': sum(x > 1 for x in ratios), 'b_faster_rounds': sum(x < 1 for x in ratios),
                'a_median_mbps': med_mbps(a), 'b_median_mbps': med_mbps(b),
                'a_instr_per_B': ib(a), 'b_instr_per_B': ib(b), 'ratios': ';'.join('%.4f' % x for x in ratios)})
if summary_rows:
    with (OUT / 'ablation_summary.csv').open('w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(summary_rows[0].keys())); w.writeheader()
        for r in summary_rows: w.writerow(r)
if pair_rows:
    with (OUT / 'ablation_pairwise.csv').open('w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(pair_rows[0].keys())); w.writeheader()
        for r in pair_rows: w.writerow(r)
(OUT / 'ablation_runs.json').write_text(json.dumps(runs, indent=2) + '\n')
for r in pair_rows:
    print('%-14s %-7s %-6s A=%-8s B=%-6s ratio=%.3f [%.3f,%.3f] wins %d/%d A=%.1f B=%.1f MB/s instr/B A=%s B=%s' % (r['run'], r['op'], r['set'], r['A'], r['B'], r['ratio_median'], r['ci_low'], r['ci_high'], r['a_faster_rounds'], r['b_faster_rounds'], r['a_median_mbps'], r['b_median_mbps'], r['a_instr_per_B'], r['b_instr_per_B']))
