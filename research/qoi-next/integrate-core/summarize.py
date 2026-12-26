#!/usr/bin/env python3
"""Summarize integrate-core paired decode benchmark rounds (stdlib only)."""
import argparse, csv, json, os, statistics, sys

BASES = ["opt_avx2", "geometry"]
VARIANTS = ["integrated", "opt_avx2", "geometry"]

def load_rounds(paths):
    out = []
    for p in paths:
        with open(p, 'r', encoding='utf-8') as f:
            d = json.load(f)
        d['_path'] = p
        out.append(d)
    return out

def r4(x):
    return '' if x is None else f'{x:.6f}'

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out-dir', required=True)
    ap.add_argument('--prefix', default='round')
    ap.add_argument('files', nargs='+')
    a = ap.parse_args()
    os.makedirs(a.out_dir, exist_ok=True)
    rounds = load_rounds(a.files)
    rows = []          # one per (round, scenario, variant)
    paired = []        # one per (round, scenario, base)
    meta = []
    for d in rounds:
        rnd = d.get('round', 0)
        for sc in d['scenarios']:
            vs = sc['variants']
            for v in VARIANTS:
                x = vs[v]
                rows.append({
                    'round': rnd, 'id': sc['id'], 'group': sc['group'], 'layout': sc['layout'],
                    'width': sc['width'], 'height': sc['height'], 'pixels': sc['pixels'],
                    'raw_bytes': sc['raw_bytes'], 'stream_bytes': sc['stream_bytes'], 'bpp': r4(sc['bpp']), 'variant': v,
                    'samples': x['samples'], 'median_ns': r4(x['median_ns']), 'p5_ns': r4(x['p5_ns']),
                    'p95_ns': r4(x['p95_ns']), 'min_ns': r4(x['min_ns']), 'max_ns': r4(x['max_ns']),
                    'mpps': r4(x['mpps']), 'instr_per_byte': r4(x.get('instr_per_input_byte')),
                    'branches_per_byte': r4(x.get('branches_per_input_byte')),
                    'branch_misses_per_byte': r4(x.get('branch_misses_per_input_byte')),
                    'hw_cycles_per_byte': r4(x.get('hw_cycles_per_input_byte')),
                    'loadavg_before': sc.get('loadavg_before', ''), 'loadavg_after': sc.get('loadavg_after', ''),
                })
            for base in BASES:
                integ = vs['integrated']; b = vs[base]
                paired.append({
                    'round': rnd, 'id': sc['id'], 'group': sc['group'], 'layout': sc['layout'],
                    'width': sc['width'], 'height': sc['height'], 'base': base,
                    'integ_median_ns': r4(integ['median_ns']), 'base_median_ns': r4(b['median_ns']),
                    'median_ratio': r4(integ['median_ns'] / b['median_ns']) if b['median_ns'] else '',
                    'integ_mpps': r4(integ['mpps']), 'base_mpps': r4(b['mpps']),
                    'mpps_ratio': r4(integ['mpps'] / b['mpps']) if b['mpps'] else '',
                    'integ_p95_ns': r4(integ['p95_ns']), 'base_p95_ns': r4(b['p95_ns']),
                    'p95_ratio': r4(integ['p95_ns'] / b['p95_ns']) if b['p95_ns'] else '',
                    'integ_instr_per_byte': r4(integ.get('instr_per_input_byte')), 'base_instr_per_byte': r4(b.get('instr_per_input_byte')),
                    'instr_ratio': r4(integ['instr_per_input_byte'] / b['instr_per_input_byte']) if b.get('instr_per_input_byte') else '',
                    'integ_branch_miss_per_byte': r4(integ.get('branch_misses_per_input_byte')), 'base_branch_miss_per_byte': r4(b.get('branch_misses_per_input_byte')),
                })
        meta.append({'round': rnd, 'file': os.path.basename(d['_path']), 'loadavg_start': d.get('loadavg_at_start'),
                     'loadavg_end': d.get('loadavg_at_end'), 'cpu_pinned': d.get('cpu_pinned'), 'samples': d.get('samples'),
                     'warmup': d.get('warmup'), 'perf_available': d.get('perf_available'), 'tsc_ghz': d.get('tsc_ghz'),
                     'build_flags': d.get('build_flags'), 'compiler': d.get('compiler')})
    def write_csv(name, data):
        path = os.path.join(a.out_dir, name)
        if not data:
            open(path, 'w', encoding='utf-8').write('')
            return path
        with open(path, 'w', encoding='utf-8', newline='') as f:
            w = csv.DictWriter(f, fieldnames=list(data[0].keys()))
            w.writeheader(); w.writerows(data)
        return path
    write_csv('bench_rows.csv', rows)
    write_csv('paired_rows.csv', paired)

    # ---- per-scenario aggregate over rounds ----
    by_scen = {}
    for r in rows:
        by_scen.setdefault(r['id'], {}).setdefault(r['variant'], []).append(r)
    paired_by = {}
    for p in paired:
        paired_by.setdefault((p['id'], p['base']), []).append(p)
    summary = []
    for sid in sorted(by_scen):
        v0 = by_scen[sid]['integrated'][0]
        rec = {'id': sid, 'group': v0['group'], 'layout': v0['layout'], 'width': v0['width'], 'height': v0['height'],
               'bpp': v0['bpp'], 'stream_bytes': v0['stream_bytes']}
        for v in VARIANTS:
            rs = sorted(by_scen[sid][v], key=lambda x: x['round'])
            rec[v + '_mpps'] = ' / '.join(f"{float(x['mpps']):.0f}" for x in rs)
            rec[v + '_mpps_vals'] = [float(x['mpps']) for x in rs]
            rec[v + '_median_ms'] = ' / '.join(f"{float(x['median_ns'])/1e6:.3f}" for x in rs)
            rec[v + '_p95_ms'] = ' / '.join(f"{float(x['p95_ns'])/1e6:.3f}" for x in rs)
            rec[v + '_instr'] = ' / '.join(f"{float(x['instr_per_byte']):.3f}" if x['instr_per_byte'] != '' else 'n/a' for x in rs)
            rec[v + '_instr_vals'] = [float(x['instr_per_byte']) if x['instr_per_byte'] != '' else None for x in rs]
        rec['integrated_rounds_ge2g'] = sum(1 for m in rec['integrated_mpps_vals'] if m >= 2000.0)
        rec['rounds'] = len(rec['integrated_mpps_vals'])
        for base in BASES:
            ps = sorted(paired_by[(sid, base)], key=lambda x: x['round'])
            ratios = [float(x['mpps_ratio']) for x in ps]
            irat = [float(x['instr_ratio']) for x in ps if x['instr_ratio'] != '']
            p95r = [float(x['p95_ratio']) for x in ps]
            rec[base + '_ratio'] = ' / '.join(f'{x:.3f}' for x in ratios)
            rec[base + '_ratio_median'] = round(statistics.median(ratios), 4)
            rec[base + '_ratio_min'] = round(min(ratios), 4)
            rec[base + '_ratio_max'] = round(max(ratios), 4)
            rec[base + '_instr_ratio_median'] = round(statistics.median(irat), 4) if irat else ''
            rec[base + '_p95_ratio_median'] = round(statistics.median(p95r), 4) if p95r else ''
        summary.append(rec)
    # CSV summary without list-valued columns
    flat = []
    for r in summary:
        flat.append({k: v for k, v in r.items() if not isinstance(v, list)})
    write_csv('paired_summary.csv', flat)

    # ---- group aggregates (weighted mpps = total pixels / total median time per round) ----
    groups = {}
    for r in rows:
        groups.setdefault((r['group'], r['layout'], r['variant'], r['round']), []).append(r)
    group_keys = sorted(set((g[0], g[1]) for g in groups))
    group_rows = []
    for g, lay in group_keys:
        rec = {'group': g, 'layout': lay}
        for v in VARIANTS:
            mpps = []; instr = []; n = 0
            allrounds = sorted(set(k[3] for k in groups if k[0] == g and k[1] == lay and k[2] == v))
            for rnd in allrounds:
                xs = groups[(g, lay, v, rnd)]
                px = sum(int(x['pixels']) for x in xs)
                ns = sum(float(x['median_ns']) for x in xs)
                mpps.append(round(px / ns * 1e3, 1) if ns else 0.0)  # px/ns = 1e3 MP/s
                n = max(n, len(xs))
            # weighted instr: sum(instr_per_raw_byte_i * raw_bytes_i) / sum(raw_bytes_i)
            for rnd in allrounds:
                xs = groups[(g, lay, v, rnd)]
                tb = sum(int(x['raw_bytes']) for x in xs)
                ins = sum(float(x['instr_per_byte'] or 0) * int(x['raw_bytes']) for x in xs)
                instr.append(round(ins / tb, 4) if tb else None)
            rec[v + '_weighted_mpps'] = ' / '.join(f'{m:.1f}' for m in mpps)
            rec[v + '_weighted_instr'] = ' / '.join('n/a' if m is None else f'{m:.3f}' for m in instr)
            rec[v + '_count'] = n
        group_rows.append(rec)
    write_csv('group_summary.csv', group_rows)

    out = {'schema': 'qoi-next-integrate-core-summary-v1', 'inputs': [m['file'] for m in meta], 'rounds': meta,
           'per_scenario': [dict(r) for r in flat],
           'group_summary': group_rows}
    with open(os.path.join(a.out_dir, 'summary.json'), 'w', encoding='utf-8') as f:
        json.dump(out, f, ensure_ascii=False, indent=1)

    # ---- console markdown tables ----
    print('## rounds')
    for m in meta:
        print(f"- R{m['round']}: loadavg {m['loadavg_start']} -> {m['loadavg_end']}, cpu={m['cpu_pinned']}, samples={m['samples']}")
    print()
    print('## per-scenario (MP/s per round | paired speed ratio integrated/base per round | instr/B)')
    print('| id | bpp | integrated MP/s | opt_avx2 MP/s | geometry MP/s | vs opt_avx2 | vs geometry | instr int/opt/geo | >=2G |')
    print('|---|---:|---|---|---|---|---|---|---:|')
    for r in summary:
        oi = '/'.join(f'{x:.2f}' if x is not None else 'n/a' for x in r['integrated_instr_vals'])
        pi = '/'.join(f'{x:.2f}' if x is not None else 'n/a' for x in r['opt_avx2_instr_vals'])
        gi = '/'.join(f'{x:.2f}' if x is not None else 'n/a' for x in r['geometry_instr_vals'])
        print(f"| {r['id']} | {float(r['bpp']):.4f} | {r['integrated_mpps']} | {r['opt_avx2_mpps']} | {r['geometry_mpps']} | {r['opt_avx2_ratio']} | {r['geometry_ratio']} | {oi} / {pi} / {gi} | {r['integrated_rounds_ge2g']}/{r['rounds']} |")
    print()
    print('## group weighted MP/s')
    print('| group | layout | integrated | opt_avx2 | geometry |')
    print('|---|---|---|---|---|')
    for r in group_rows:
        print(f"| {r['group']} | {r['layout']} | {r['integrated_weighted_mpps']} | {r['opt_avx2_weighted_mpps']} | {r['geometry_weighted_mpps']} |")

if __name__ == '__main__':
    main()
