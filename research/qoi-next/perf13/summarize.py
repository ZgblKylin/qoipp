#!/usr/bin/env python3
"""Summarise perf13 raw repeated samples: median/p10/p90/min/dispersion and paired ratios."""
import argparse, csv, json, math, shutil, statistics
from collections import OrderedDict, defaultdict
from pathlib import Path

def percentile(vals, p):
    v = sorted(vals)
    if not v: return float('nan')
    if len(v) == 1: return v[0]
    k = (len(v) - 1) * p / 100.0
    f = math.floor(k); c = math.ceil(k)
    if f == c: return v[int(k)]
    return v[f] + (v[c] - v[f]) * (k - f)

def stats(vals):
    n = len(vals)
    med = percentile(vals, 50)
    mean = statistics.fmean(vals) if n else float('nan')
    sd = statistics.stdev(vals) if n > 1 else 0.0
    mad = percentile([abs(x - med) for x in vals], 50)
    return {
        'n': n, 'median': med, 'p10': percentile(vals, 10), 'p90': percentile(vals, 90),
        'min': min(vals), 'max': max(vals), 'mean': mean, 'stdev': sd,
        'cv_pct': (100.0 * sd / mean) if mean else float('nan'),
        'mad_pct': (100.0 * mad / med) if med else float('nan'),
    }

def fmt_num(x, digits=6):
    if isinstance(x, int): return str(x)
    if isinstance(x, float): return f'{x:.{digits}f}'
    return str(x)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--runs-json', required=True)
    ap.add_argument('--out-dir', required=True)
    ap.add_argument('--copy-raw', action='store_true')
    args = ap.parse_args()
    runs = json.load(open(args.runs_json, encoding='utf-8'))
    outdir = Path(args.out_dir); outdir.mkdir(parents=True, exist_ok=True)
    rawout = outdir / 'raw_samples'
    if args.copy_raw: rawout.mkdir(parents=True, exist_ok=True)
    all_rows = []; all_json = []
    for run in runs:
        raw_csv = Path(run['raw_csv'])
        with open(raw_csv, encoding='utf-8', newline='') as f:
            rows = list(csv.DictReader(f))
        if args.copy_raw: shutil.copyfile(raw_csv, rawout / raw_csv.name)
        groups = OrderedDict()
        for r in rows:
            key = (r['label'], r['op'])
            groups.setdefault(key, []).append(r)
        seen_n = sorted(set(len(v) for v in groups.values()))
        if seen_n != [int(run['samples'])]:
            print(f"WARNING {run['id']}: sample counts {seen_n} != configured {run['samples']}")
        by_round = {(r['label'], r['op'], int(r['round'])): float(r['mbps']) for r in rows}
        for (label, op), grp in groups.items():
            mbps = [float(r['mbps']) for r in grp]
            passes = [int(r['passes']) for r in grp]
            elapsed_ms = [int(r['elapsed_ns']) / 1e6 for r in grp]
            us_per_pass = [int(r['elapsed_ns']) / int(r['passes']) / 1000.0 for r in grp]
            s = stats(mbps); sp = stats(passes); se = stats(elapsed_ms); su = stats(us_per_pass)
            total_bytes = sum(int(r['total_bytes']) for r in grp)
            total_ns = sum(int(r['elapsed_ns']) for r in grp)
            agg_mbps = total_bytes * 1000.0 / total_ns
            cpu_values = sorted(set(int(r['cpu']) for r in grp))
            baseline = run.get('baseline')
            paired = {'median': None, 'p10': None, 'p90': None, 'min': None, 'max': None, 'delta_pct_median': None, 'n': 0}
            if baseline and (baseline, op) in groups and any((baseline, op, int(r['round'])) in by_round for r in grp):
                ratios = []
                for r in grp:
                    b = by_round.get((baseline, op, int(r['round'])))
                    if b is not None: ratios.append(float(r['mbps']) / b)
                if ratios:
                    rs = stats(ratios)
                    paired = {'median': rs['median'], 'p10': rs['p10'], 'p90': rs['p90'], 'min': rs['min'], 'max': rs['max'], 'delta_pct_median': (rs['median'] - 1.0) * 100.0, 'n': len(ratios)}
            out = {
                'experiment': run['experiment'], 'run_id': run['id'], 'workload': run['workload'], 'layout': run['format'],
                'label': label, 'op': op, 'n_samples': len(grp), 'items': int(grp[0]['items']),
                'raw_bytes_per_pass': int(grp[0]['raw_bytes_per_pass']),
                'passes_min': min(passes), 'passes_median': sp['median'], 'passes_max': max(passes),
                'elapsed_ms_median': se['median'], 'us_per_pass_median': su['median'],
                'mbps_median': s['median'], 'mbps_p10': s['p10'], 'mbps_p90': s['p90'],
                'mbps_min': s['min'], 'mbps_max': s['max'], 'mbps_mean': s['mean'], 'mbps_stdev': s['stdev'],
                'mbps_cv_pct': s['cv_pct'], 'mbps_mad_pct': s['mad_pct'], 'aggregate_mbps': agg_mbps,
                'baseline_label': baseline or '', 'paired_ratio_median': paired['median'], 'paired_ratio_p10': paired['p10'],
                'paired_ratio_p90': paired['p90'], 'paired_ratio_min': paired['min'], 'paired_ratio_max': paired['max'],
                'paired_delta_pct_median': paired['delta_pct_median'], 'paired_n': paired['n'],
                'us_per_frame_median': su['median'] if run['workload'] in ('frame','frame_probe') else None,
                'cpu_pinned': ','.join(str(x) for x in cpu_values),
            }
            all_rows.append(out)
            all_json.append({'summary': out, 'run': {k: run[k] for k in ('id','experiment','workload','format','manifest','plugins','ops','baseline','samples','target_ms','warmup_ms','seed','cpu','command','verify_csv','log') if k in run}})
    fields = list(all_rows[0].keys())
    with open(outdir / 'timing_summary.csv', 'w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for r in all_rows: w.writerow({k: ('' if v is None else fmt_num(v)) for k, v in r.items()})
    with open(outdir / 'timing_summary.json', 'w', encoding='utf-8') as f:
        json.dump(all_json, f, ensure_ascii=False, indent=2)
    print(f'wrote {len(all_rows)} summary rows to {outdir}')

if __name__ == '__main__':
    main()
